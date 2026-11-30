#include "analysis.hpp"
#include "live_view.hpp"
#include <alsa/asoundlib.h>
#include <cerrno>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
namespace {
std::atomic<bool> stop_requested{false};
std::mutex print_mutex;
void handle_signal(int) { stop_requested = true; }

struct Source {
    std::string label;
    std::string device;
    unsigned rate = 0;
};
struct Capture {
    Source source;
    snd_pcm_t* pcm = nullptr;
    fs::path wav;
    int64_t started_unix_ns = 0;
    uint64_t frames = 0;
    unsigned recoveries = 0;
    std::string error;
};

void help() {
    std::cout << "Usage :\n"
              << "  dauphins-live --list\n"
              << "  dauphins-live --source nom=peripherique@Hz [--source ...] [--duration secondes] [--live] [--out dossier]\n"
              << "  dauphins-live --analyze fichier.wav [--out dossier] [--detect-clicks] [--click-low-hz Hz] [--click-high-hz Hz]\n"
              << "  --click-threshold-db 12 --click-min-peak-dbfs -70 --click-gap-ms 1 ajustent les candidats.\n"
              << "Exemple : --source pc=plughw:1,6@48000 --source hydromoth=plughw:2,0@384000\n"
              << "--live ouvre un spectrogramme glissant (10 s par defaut) pour chaque source.\n"
              << "  --live-width 1200 --live-height 280 agrandit chaque panneau.\n"
              << "A la fermeture du direct, parcourez les impulsions candidates de chaque voie.\n";
}
unsigned number(const std::string& s, const char* option) {
    size_t pos = 0;
    const unsigned long value = std::stoul(s, &pos);
    if (pos != s.size() || value == 0 || value > 100000000)
        throw std::runtime_error(std::string("Valeur incorrecte pour ") + option);
    return static_cast<unsigned>(value);
}
Source parse_source(const std::string& s) {
    const auto eq = s.find('='), at = s.rfind('@');
    if (eq == std::string::npos || at == std::string::npos || eq == 0 || at <= eq + 1 || at + 1 == s.size())
        throw std::runtime_error("Syntaxe attendue : --source nom=peripherique@Hz");
    Source source{s.substr(0, eq), s.substr(eq + 1, at - eq - 1), number(s.substr(at + 1), "Hz")};
    if (source.rate < 8000 || source.rate > 384000) throw std::runtime_error("Frequence : 8000..384000 Hz");
    if (source.label == "." || source.label == ".." ||
        !std::all_of(source.label.begin(), source.label.end(), [](unsigned char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                   (c >= '0' && c <= '9') || c == '_' || c == '-';
        })) throw std::runtime_error("Nom de source : lettres, chiffres, _ ou -");
    return source;
}
std::string session_name() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utc{};
    gmtime_r(&now, &utc);
    std::ostringstream out;
    out << std::put_time(&utc, "%Y%m%d-%H%M%S");
    return out.str();
}
void list_devices() {
    int card = -1;
    if (snd_card_next(&card) < 0) throw std::runtime_error("Enumeration ALSA echouee");
    while (card >= 0) {
        snd_ctl_t* ctl = nullptr;
        const std::string name = "hw:" + std::to_string(card);
        if (snd_ctl_open(&ctl, name.c_str(), 0) >= 0) {
            snd_ctl_card_info_t* card_info;
            snd_ctl_card_info_alloca(&card_info);
            if (snd_ctl_card_info(ctl, card_info) == 0)
                std::cout << "Carte " << card << " : " << snd_ctl_card_info_get_name(card_info) << '\n';
            int device = -1;
            while (snd_ctl_pcm_next_device(ctl, &device) >= 0 && device >= 0) {
                snd_pcm_info_t* info;
                snd_pcm_info_alloca(&info);
                snd_pcm_info_set_device(info, device);
                snd_pcm_info_set_subdevice(info, 0);
                snd_pcm_info_set_stream(info, SND_PCM_STREAM_CAPTURE);
                if (snd_ctl_pcm_info(ctl, info) == 0)
                    std::cout << "  plughw:" << card << ',' << device << "  "
                              << snd_pcm_info_get_name(info) << '\n';
            }
            snd_ctl_close(ctl);
        }
        if (snd_card_next(&card) < 0) break;
    }
    std::cout << "plughw peut convertir la frequence/les canaux ; hw: demande le format natif.\n";
}
void put16(std::ostream& out, uint16_t v) {
    const char bytes[2] = {static_cast<char>(v), static_cast<char>(v >> 8)};
    out.write(bytes, 2);
}
void put32(std::ostream& out, uint32_t v) {
    const char bytes[4] = {static_cast<char>(v), static_cast<char>(v >> 8),
                           static_cast<char>(v >> 16), static_cast<char>(v >> 24)};
    out.write(bytes, 4);
}
void header(std::ostream& out, unsigned rate, uint32_t bytes) {
    out.seekp(0);
    out.write("RIFF", 4); put32(out, bytes + 36);
    out.write("WAVEfmt ", 8); put32(out, 16); put16(out, 1); put16(out, 1);
    put32(out, rate); put32(out, rate * 2); put16(out, 2); put16(out, 16);
    out.write("data", 4); put32(out, bytes);
}
void prepare(Capture& c) {
    int err = snd_pcm_open(&c.pcm, c.source.device.c_str(), SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK);
    if (err < 0) throw std::runtime_error(snd_strerror(err));
    err = snd_pcm_set_params(c.pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                             1, c.source.rate, 1, 100000);
    if (err < 0) {
        snd_pcm_close(c.pcm); c.pcm = nullptr;
        throw std::runtime_error(snd_strerror(err));
    }
}
void capture(Capture& c, double seconds, LiveView* live, size_t source_index) {
    c.started_unix_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    std::ofstream file(c.wav, std::ios::binary | std::ios::trunc);
    if (!file) { c.error = "Creation WAV echouee"; return; }
    header(file, c.source.rate, 0);
    std::vector<int16_t> samples(std::max(256u, c.source.rate / 100));
    std::vector<char> encoded(samples.size() * 2);
    const uint64_t wanted = static_cast<uint64_t>(seconds * c.source.rate);
    const uint64_t limit = (UINT32_MAX - 36u) / 2u;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds + 2.0);
    uint64_t status_frames = 0;
    double status_power = 0.0, status_peak = 0.0;
    while (!stop_requested && c.frames < wanted && c.frames < limit) {
        if (std::chrono::steady_clock::now() > deadline) { c.error = "Delai de capture depasse"; break; }
        const auto n = snd_pcm_readi(c.pcm, samples.data(), std::min<uint64_t>(samples.size(), wanted - c.frames));
        if (n == -EAGAIN || n == 0) { snd_pcm_wait(c.pcm, 100); continue; }
        if (n < 0) {
            const int err = snd_pcm_recover(c.pcm, static_cast<int>(n), 1);
            if (err < 0) { c.error = snd_strerror(err); break; }
            ++c.recoveries; continue;
        }
        for (snd_pcm_sframes_t i = 0; i < n; ++i) {
            encoded[2 * i] = static_cast<char>(samples[i]);
            encoded[2 * i + 1] = static_cast<char>(static_cast<uint16_t>(samples[i]) >> 8);
        }
        file.write(encoded.data(), n * 2);
        if (!file) { c.error = "Ecriture WAV echouee"; break; }
        if (live) live->push(source_index, samples.data(), static_cast<size_t>(n));
        for (snd_pcm_sframes_t i = 0; i < n; ++i) {
            const double x = samples[i] / 32768.0;
            status_power += x * x;
            status_peak = std::max(status_peak, std::abs(x));
        }
        status_frames += static_cast<uint64_t>(n);
        if (status_frames >= c.source.rate) {
            const double rms_dbfs = 20.0 * std::log10(std::max(std::sqrt(status_power / status_frames), 1e-10));
            const double peak_dbfs = 20.0 * std::log10(std::max(status_peak, 1e-10));
            std::lock_guard lock(print_mutex);
            std::cout << c.source.label << " : RMS " << std::fixed << std::setprecision(1) << rms_dbfs
                      << " dBFS, crete " << peak_dbfs << " dBFS\n";
            if (live) live->set_levels(source_index, rms_dbfs, peak_dbfs);
            status_frames = 0; status_power = 0; status_peak = 0;
        }
        c.frames += static_cast<uint64_t>(n);
    }
    header(file, c.source.rate, static_cast<uint32_t>(c.frames * 2));
    file.close();
    if (c.frames == limit) c.error = "Limite de taille WAV RIFF atteinte";
    std::lock_guard lock(print_mutex);
    std::cout << c.source.label << " : " << std::fixed << std::setprecision(2)
              << double(c.frames) / c.source.rate << " s, " << c.recoveries << " recuperation(s)"
              << (c.error.empty() ? "" : ", erreur : " + c.error) << '\n';
}
std::string quoted(std::string s) {
    std::string out = "\"";
    for (char c : s) { if (c == '"') out += '"'; out += c; }
    return out + '"';
}

bool review_clicks(const fs::path& folder) {
    // CMake supplies an absolute source path, including for out-of-tree builds.
    const fs::path viewer = fs::path(__FILE__).parent_path().parent_path() / "tools/voir_impulsions.py";
    std::cout << "Ouverture des impulsions : " << folder << std::endl;
    const pid_t child = fork();
    if (child == 0) {
        execlp("python3", "python3", viewer.c_str(), folder.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    if (child > 0) {
        int status;
        pid_t result;
        do { result = waitpid(child, &status, 0); } while (result < 0 && errno == EINTR);
        if (result == child && WIFEXITED(status) && WEXITSTATUS(status) == 0) return true;
    }
    std::cerr << "Ouverture du visualiseur impossible. Pour consulter les resultats : python3 "
              << viewer << ' ' << folder << '\n';
    return false;
}
} // namespace

int main(int argc, char** argv) {
    try {
        std::vector<Source> sources;
        fs::path output = "captures", input;
        AnalysisOptions opts;
        ClickOptions clicks;
        bool explicit_click_low = false;
        double duration = 10.0;
        double window_seconds = 10.0;
        unsigned live_width = 720, live_height = 180;
        bool list = false, output_given = false, live_enabled = false;
        bool live_size_given = false;
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            auto value = [&]() -> std::string {
                if (++i >= argc) throw std::runtime_error("Argument manquant apres " + arg);
                return argv[i];
            };
            auto real_value = [&]() -> double {
                const auto s = value();
                size_t pos = 0;
                const double n = std::stod(s, &pos);
                if (pos != s.size() || !std::isfinite(n))
                    throw std::runtime_error("Valeur numerique incorrecte apres " + arg);
                return n;
            };
            if (arg == "--help" || arg == "-h") { help(); return 0; }
            else if (arg == "--list") list = true;
            else if (arg == "--source") sources.push_back(parse_source(value()));
            else if (arg == "--out") { output = value(); output_given = true; }
            else if (arg == "--analyze") input = value();
            else if (arg == "--detect-clicks") clicks.enabled = true;
            else if (arg == "--click-low-hz") { clicks.enabled = true; explicit_click_low = true; clicks.low_hz = real_value(); }
            else if (arg == "--click-high-hz") { clicks.enabled = true; clicks.high_hz = real_value(); }
            else if (arg == "--click-threshold-db") { clicks.enabled = true; clicks.threshold_db = real_value(); }
            else if (arg == "--click-min-peak-dbfs") { clicks.enabled = true; clicks.min_peak_dbfs = real_value(); }
            else if (arg == "--click-gap-ms") { clicks.enabled = true; clicks.min_gap_ms = real_value(); }
            else if (arg == "--live") live_enabled = true;
            else if (arg == "--live-width") {
                live_width = number(value(), "live-width");
                live_size_given = true;
                if (live_width < 320 || live_width > 1600)
                    throw std::runtime_error("Largeur des panneaux : 320..1600 pixels");
            }
            else if (arg == "--live-height") {
                live_height = number(value(), "live-height");
                live_size_given = true;
                if (live_height < 100 || live_height > 500)
                    throw std::runtime_error("Hauteur des panneaux : 100..500 pixels");
            }
            else if (arg == "--fft") opts.fft_size = number(value(), "fft");
            else if (arg == "--hop") opts.hop = number(value(), "hop");
            else if (arg == "--max-hz") opts.max_hz = number(value(), "max-hz");
            else if (arg == "--window-seconds") {
                size_t pos = 0; const auto s = value();
                window_seconds = std::stod(s, &pos);
                if (pos != s.size() || !std::isfinite(window_seconds) ||
                    window_seconds < 1 || window_seconds > 60)
                    throw std::runtime_error("Fenetre de 1 a 60 secondes");
            }
            else if (arg == "--duration") {
                size_t pos = 0; const auto s = value();
                duration = std::stod(s, &pos);
                if (pos != s.size() || !std::isfinite(duration) || duration < 0.1 || duration > 3600)
                    throw std::runtime_error("Duree : 0,1..3600 secondes");
            } else throw std::runtime_error("Option inconnue : " + arg);
        }
        validate_options(opts);
        if (live_size_given && !live_enabled) throw std::runtime_error("--live-width et --live-height exigent --live");
        if (list) {
            if (!sources.empty() || !input.empty() || live_enabled)
                throw std::runtime_error("--list est utilise seul");
            list_devices(); return 0;
        }
        if (!input.empty()) {
            if (!sources.empty() || live_enabled)
                throw std::runtime_error("--analyze ne peut pas utiliser --source ni --live");
            if (!output_given) output = input.parent_path() / input.stem();
            analyze_wav(input, output, opts, clicks);
            return 0;
        }
        if (sources.empty()) { help(); return 2; }
        if (live_enabled) clicks.enabled = true;
        for (size_t i = 0; i < sources.size(); ++i)
            for (size_t j = 0; j < i; ++j)
                if (sources[i].label == sources[j].label) throw std::runtime_error("Nom de source repete");
        output /= session_name();
        fs::create_directories(output);
        std::signal(SIGINT, handle_signal);
        std::signal(SIGTERM, handle_signal);
        std::vector<std::unique_ptr<Capture>> captures;
        bool failed = false;
        for (const auto& source : sources) {
            auto c = std::make_unique<Capture>();
            c->source = source;
            c->wav = output / (source.label + ".wav");
            try { prepare(*c); }
            catch (const std::exception& e) {
                c->error = e.what(); failed = true;
                std::cerr << source.label << " (" << source.device << ") indisponible : " << e.what() << '\n';
            }
            captures.push_back(std::move(c));
        }
        std::unique_ptr<LiveView> live;
        if (live_enabled) {
            std::vector<std::pair<std::string, unsigned>> names;
            for (const auto& c : captures) names.emplace_back(c->source.label, c->source.rate);
            live = std::make_unique<LiveView>(names, opts, window_seconds, live_width, live_height);
        }
        std::atomic<unsigned> active{0};
        for (auto& c : captures) if (c->pcm) ++active;
        std::vector<std::thread> workers;
        for (size_t i = 0; i < captures.size(); ++i) if (captures[i]->pcm) {
            Capture* ptr = captures[i].get();
            workers.emplace_back([ptr, duration, view = live.get(), i, &active] {
                capture(*ptr, duration, view, i);
                --active;
            });
        }
        if (live) live->show(stop_requested, active);
        for (auto& worker : workers) worker.join();
        live.reset();
        std::vector<fs::path> review_folders;
        for (auto& c : captures) {
            if (c->pcm) { snd_pcm_close(c->pcm); c->pcm = nullptr; }
            if (!c->error.empty()) failed = true;
            if (c->frames) {
                try {
                    const auto folder = output / c->source.label;
                    auto source_clicks = clicks;
                    // Permit the automatic detector on lower-rate live inputs too.
                    if (live_enabled && !explicit_click_low && source_clicks.low_hz >= 0.45 * c->source.rate)
                        source_clicks.low_hz = 0.2 * c->source.rate;
                    analyze_wav(c->wav, folder, opts, source_clicks);
                    if (live_enabled) review_folders.push_back(folder);
                }
                catch (const std::exception& e) {
                    failed = true; c->error += std::string(" Analyse : ") + e.what();
                    std::cerr << c->source.label << " : " << e.what() << '\n';
                }
            }
        }
        std::ofstream session(output / "session.csv");
        session << "source,device,requested_rate_hz,started_unix_ns,frames,recoveries,error\n";
        for (const auto& c : captures)
            session << quoted(c->source.label) << ',' << quoted(c->source.device) << ',' << c->source.rate
                    << ',' << c->started_unix_ns << ',' << c->frames << ',' << c->recoveries
                    << ',' << quoted(c->error) << '\n';
        std::cout << "Resultats : " << fs::absolute(output) << '\n';
        session.close();
        for (const auto& folder : review_folders)
            if (!review_clicks(folder)) failed = true;
        return failed ? 1 : 0;
    } catch (const std::exception& e) {
        std::cerr << "Erreur : " << e.what() << '\n';
        return 2;
    }
}
