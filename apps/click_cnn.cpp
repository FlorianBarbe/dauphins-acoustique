#include "wav_io.hpp"
#include "spectrum.hpp"
#include <optional>
#include "click_cnn_cuda.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace click_cnn;

float logistic(float x) { return 1.f / (1.f + std::exp(-std::clamp(x, -30.f, 30.f))); }

void normalize(Block& x) {
    // First difference reduces low-frequency rumble. RMS normalization follows it.
    for (int i = width - 1; i > 0; --i) x[i] -= x[i-1];
    x[0] = 0;
    float energy = 0;
    for (float v : x) energy += v*v;
    const float scale = 1.f / std::max(std::sqrt(energy/width), 1e-5f);
    for (float& v : x) v *= scale;
}

struct Model {
    std::array<std::array<float, kernel>, filters> conv{};
    std::array<float, filters> biases{}, head{};
    float intercept = 0;

    float predict(const Block& x, std::array<int, filters>& positions,
                  std::array<float, filters>& peaks) const {
        float score = intercept;
        for (int f = 0; f < filters; ++f) {
            positions[f] = -1;
            peaks[f] = 0;
            for (int t = 0; t < hops; ++t) {
                float value = biases[f];
                for (int k = 0; k < kernel; ++k)
                    value += conv[f][k] * x[t*stride+k];
                if (value > peaks[f]) {
                    peaks[f] = value;
                    positions[f] = t*stride;
                }
            }
            score += head[f] * peaks[f];
        }
        return logistic(score);
    }

    float predict(const Block& x) const {
        std::array<int, filters> positions{};
        std::array<float, filters> peaks{};
        return predict(x, positions, peaks);
    }

    void train(const Example& e, float lr) {
        std::array<int, filters> positions{};
        std::array<float, filters> peaks{};
        const float delta = predict(e.audio, positions, peaks) - e.label;
        for (int f = 0; f < filters; ++f) {
            if (positions[f] >= 0) {
                const float gradient = delta * head[f];
                for (int k = 0; k < kernel; ++k)
                    conv[f][k] -= lr * gradient * e.audio[positions[f]+k];
                biases[f] -= lr * gradient;
            }
            head[f] -= lr * delta * peaks[f];
        }
        intercept -= lr * delta;
    }

    void save(const std::string& path) const {
        std::ofstream out(path);
        out.precision(std::numeric_limits<float>::max_digits10);
        out << "dauphins-cnn-v1 " << rate << ' ' << intercept << '\n';
        for (int f=0; f<filters; ++f) {
            out << biases[f] << ' ' << head[f];
            for (float v : conv[f]) out << ' ' << v;
            out << '\n';
        }
        if (!out) throw std::runtime_error("Impossible d’enregistrer le modèle");
    }

    void load(const std::string& path) {
        std::ifstream in(path);
        std::string magic;
        int fs = 0;
        if (!(in >> magic >> fs >> intercept) || magic != "dauphins-cnn-v1" || fs != rate)
            throw std::runtime_error("Modèle absent ou incompatible");
        for (int f=0; f<filters; ++f) {
            in >> biases[f] >> head[f];
            for (float& v : conv[f]) in >> v;
        }
        if (!in) throw std::runtime_error("Modèle tronqué");
    }
};

std::vector<Example> load_examples(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Manifest absent");
    std::vector<Example> data;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0]=='#') continue;
        const auto first=line.find('\t'), second=line.find('\t', first+1);
        if (first==std::string::npos || second==std::string::npos)
            throw std::runtime_error("Manifest attendu : label, seconde, WAV (tabulations)");
        const auto label=line.substr(0, first);
        if (label!="clic" && label!="bruit") throw std::runtime_error("Étiquette inconnue");
        const double time=std::stod(line.substr(first+1,second-first-1));
        std::ifstream wav(line.substr(second+1),std::ios::binary);
        const auto info=read_header(wav);
        if (info.rate!=rate || !std::isfinite(time) || time<0 || time>double(info.samples)/rate)
            throw std::runtime_error("WAV 384 kHz requis et instant dans le fichier");
        const auto center=static_cast<int64_t>(std::llround(time*rate));
        if (center<width/2 || center+width/2>static_cast<int64_t>(info.samples))
            throw std::runtime_error("Étiquette trop près d’un bord");
        wav.seekg(info.data_at+std::streamoff((center-width/2)*2));
        Example e{{},label=="clic"};
        for (float& v : e.audio) v=static_cast<float>(sample(wav));
        normalize(e.audio);
        data.push_back(e);
    }
    return data;
}

void train(const std::string& manifest,const std::string& path, bool cuda) {
    auto data=load_examples(manifest);
    const auto positives=std::count_if(data.begin(),data.end(),[](auto& e){return e.label;});
    if (positives==0 || size_t(positives)==data.size())
        throw std::runtime_error("Il faut les deux classes");
    Model m;
    std::mt19937 rng(42);
    std::normal_distribution<float> init(0,.1f);
    for (auto& f:m.conv) for (float& v:f) v=init(rng);
    for (float& v:m.head) v=init(rng);
    if (cuda) {
#ifdef DAUPHINS_WITH_CUDA
        std::array<float, parameters> weights{};
        for (int f = 0; f < filters; ++f) {
            const int base = f * (kernel + 2);
            std::copy(m.conv[f].begin(), m.conv[f].end(), weights.begin() + base);
            weights[base + kernel] = m.biases[f];
            weights[base + kernel + 1] = m.head[f];
        }
        weights.back() = m.intercept;
        train_cuda(data, weights);
        for (int f = 0; f < filters; ++f) {
            const int base = f * (kernel + 2);
            std::copy_n(weights.begin() + base, kernel, m.conv[f].begin());
            m.biases[f] = weights[base + kernel];
            m.head[f] = weights[base + kernel + 1];
        }
        m.intercept = weights.back();
#else
        throw std::runtime_error("Recompiler avec -DDAUPHINS_WITH_CUDA=ON pour utiliser --cuda");
#endif
    } else {
        for (int epoch=0; epoch<100; ++epoch) {
            std::shuffle(data.begin(),data.end(),rng);
            for (const auto& e:data) m.train(e,.003f);
        }
    }
    m.save(path);
    std::cout << positives << " clics et " << data.size()-positives
              << " bruits utilisés. Modèle : " << path << '\n';
}

class NoiseGate {
    using Bands = std::array<double, 4>;
    static constexpr int edges[] = {25000, 50000, 80000, 120000, 160000};
    std::vector<std::complex<double>> bins = std::vector<std::complex<double>>(width);
    Block taper{};
    Bands minimum{};

    Bands power(const Block& x) {
        for (int i = 0; i < width; ++i) bins[i] = x[i] * taper[i];
        fft(bins);
        Bands energy{};
        for (size_t j = 0; j < energy.size(); ++j)
            for (int k = (edges[j] * width + rate - 1) / rate;
                 k < (edges[j+1] * width + rate - 1) / rate; ++k)
                energy[j] += std::norm(bins[k]);
        return energy;
    }

public:
    NoiseGate(const std::string& reference, double db) {
        for (int i = 0; i < width; ++i)
            taper[i] = float(.5 - .5 * std::cos(2 * spectrum_pi * i / width));
        std::ifstream in(reference, std::ios::binary);
        const auto info = read_header(in);
        if (info.rate != rate) throw std::runtime_error("Référence HydroMoth à 384 kHz requise");
        in.seekg(info.data_at);
        std::array<std::vector<double>, 4> levels;
        constexpr int interval = rate / 100;
        for (uint64_t start = 0; start + width <= info.samples; start += interval) {
            in.seekg(info.data_at + std::streamoff(start * 2));
            Block x{};
            bool clean = true;
            for (auto& value : x) {
                value = float(sample(in));
                clean &= value > -1.f && value < 32767.f / 32768.f;
            }
            if (!clean) continue;
            const auto energy = power(x);
            for (size_t j = 0; j < levels.size(); ++j) levels[j].push_back(energy[j]);
        }
        if (levels.front().size() < 100)
            throw std::runtime_error("Référence trop courte : au moins 1 s exploitable");
        for (size_t j = 0; j < levels.size(); ++j) {
            auto& x = levels[j];
            const auto q = x.begin() + (x.size() - 1) * 99 / 100;
            std::nth_element(x.begin(), q, x.end());
            minimum[j] = std::max(*q, 1e-12) * std::pow(10., db / 10.);
        }
    }

    bool accepts(const Block& x) {
        const auto energy = power(x);
        unsigned above = 0;
        for (size_t j = 0; j < energy.size(); ++j) above += energy[j] >= minimum[j];
        return above >= 2 && (energy[2] >= minimum[2] || energy[3] >= minimum[3]);
    }
};

// Overlapping PCM windows share the same inference path in replay and live.
void scan(std::istream& in, uint64_t remaining, const Model& model, float threshold, bool pace, NoiseGate* gate) {
    Block x{};
    constexpr int step=width/2;
    const bool raw = remaining == std::numeric_limits<uint64_t>::max();
    uint64_t offset=0;
    int next_status=1;
    double last=-10, first=-10;
    int count=0;
    const auto start=std::chrono::steady_clock::now();
    for (;;) {
        const int needed=offset==0?width:step;
        if (remaining < static_cast<unsigned>(needed)) break;
        std::array<unsigned char, 2*width> bytes{};
        if (!in.read(reinterpret_cast<char*>(bytes.data()), 2*needed)) {
            if (raw && in.eof() && in.gcount()%2==0) break;
            throw std::runtime_error("Signal PCM tronqué ou illisible");
        }
        if (offset) std::copy(x.begin()+step,x.end(),x.begin());
        for (int i=0;i<needed;++i) {
            const unsigned v=bytes[2*i] | unsigned(bytes[2*i+1])<<8;
            x[width-needed+i]=static_cast<int16_t>(v)/32768.f;
        }
        if (!raw) remaining-=needed;
        const double time=double(offset+width/2)/rate;
        if (pace && offset%(step*16)==0)
            std::this_thread::sleep_until(start+std::chrono::duration<double>(time));
        offset+=step;
        if ((raw || pace) && time>=next_status) {
            if (time-last>=1) std::cout << time << ",,aucun_clic_detecte" << std::endl;
            ++next_status;
        }
        float energy=0;
        for (int i=1;i<width;++i) {
            const float dx=x[i]-x[i-1];
            energy+=dx*dx;
        }
        if (energy/width<4e-7f || time-last<.004) continue;
        if (gate && !gate->accepts(x)) continue;
        auto y=x;
        normalize(y);
        const float score=model.predict(y);
        if (score<threshold) continue;
        if (time-last>.15 || time-first>.4) { first=time; count=0; }
        ++count;
        last=time;
        std::cout << time << ',' << score << ',' << (count>=3?"train_probable":"clic_probable") << std::endl;
    }
}
}

int main(int argc,char** argv) {
    try {
        if ((argc==4 || argc==5) && std::string(argv[1])=="train") {
            if (argc==5 && std::string(argv[4])!="--cuda")
                throw std::runtime_error("Option attendue : --cuda");
            train(argv[2],argv[3],argc==5);
            return 0;
        }
        if (argc>=4 && std::string(argv[1])=="replay") {
            Model model;
            model.load(argv[2]);
            float threshold=.9f;
            int arg=4;
            if (arg<argc && std::string(argv[arg]).rfind("--",0)!=0)
                threshold=std::stof(argv[arg++]);
            if (!(threshold>0 && threshold<1)) throw std::runtime_error("Seuil dans ]0,1[ requis");
            bool pace=false;
            std::optional<NoiseGate> gate;
            while (arg<argc) {
                const std::string opt=argv[arg++];
                if (opt=="--temps-reel") pace=true;
                else if (opt=="--seuil-bruit" && arg+1<argc && !gate) {
                    const std::string reference=argv[arg++];
                    const double db=std::stod(argv[arg++]);
                    if (!(db>=0 && db<=60)) throw std::runtime_error("Marge bruit entre 0 et 60 dB");
                    gate.emplace(reference,db);
                } else throw std::runtime_error("Option replay invalide : "+opt);
            }
            auto* trigger=gate ? &*gate : nullptr;
            std::cout << "temps_s,score,evenement\n";
            if (std::string(argv[3])=="-") {
                scan(std::cin,std::numeric_limits<uint64_t>::max(),model,threshold,false,trigger);
            } else {
                std::ifstream wav(argv[3],std::ios::binary);
                const auto info=read_header(wav);
                if (info.rate!=rate) throw std::runtime_error("WAV mono PCM16 à 384 kHz requis");
                wav.seekg(info.data_at);
                scan(wav,info.samples,model,threshold,pace,trigger);
            }
            return 0;
        }
        std::cerr << "dauphins-cnn train etiquettes.tsv modele.txt [--cuda]\n"
                  << "dauphins-cnn replay modele.txt fichier.wav|- [seuil] [--temps-reel] [--seuil-bruit reference.wav marge_db]\n";
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "Erreur : " << e.what() << '\n';
        return 1;
    }
}
