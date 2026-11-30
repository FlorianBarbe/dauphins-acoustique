#include "analysis.hpp"

#include <png.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace {
constexpr double pi = 3.14159265358979323846;
uint16_t u16(std::istream& in) {
    unsigned char b[2]; if (!in.read(reinterpret_cast<char*>(b), 2)) throw std::runtime_error("WAV tronque");
    return static_cast<uint16_t>(b[0] | b[1] << 8);
}
uint32_t u32(std::istream& in) {
    unsigned char b[4]; if (!in.read(reinterpret_cast<char*>(b), 4)) throw std::runtime_error("WAV tronque");
    return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
}
struct Wav {
    unsigned rate = 0;
    uint64_t samples = 0;
    std::streampos data_at{};
};
Wav read_header(std::ifstream& in) {
    char id[4];
    if (!in.read(id, 4) || std::string(id, 4) != "RIFF") throw std::runtime_error("WAV RIFF attendu");
    (void)u32(in);
    if (!in.read(id, 4) || std::string(id, 4) != "WAVE") throw std::runtime_error("WAVE attendu");
    Wav wav;
    bool fmt = false, data = false;
    while (in.read(id, 4)) {
        const auto bytes = u32(in);
        const auto start = in.tellg();
        const std::string chunk(id, 4);
        if (chunk == "fmt ") {
            if (bytes < 16) throw std::runtime_error("Chunk fmt invalide");
            const auto codec = u16(in), channels = u16(in);
            wav.rate = u32(in);
            const auto byte_rate = u32(in);
            const auto align = u16(in), bits = u16(in);
            if (codec != 1 || channels != 1 || bits != 16 || wav.rate < 8000 ||
                align != 2 || byte_rate != wav.rate * 2)
                throw std::runtime_error("WAV attendu : PCM signe 16 bits mono");
            fmt = true;
        } else if (chunk == "data") {
            wav.samples = bytes / 2;
            wav.data_at = start;
            if (bytes % 2) throw std::runtime_error("Taille de donnees WAV invalide");
            data = true;
            break;
        }
        in.seekg(start + std::streamoff(bytes + (bytes & 1)));
        if (!in) throw std::runtime_error("Chunk WAV invalide");
    }
    if (!fmt || !data || !wav.samples) throw std::runtime_error("WAV vide ou en-tete incomplet");
    return wav;
}
double sample(std::istream& in) {
    return static_cast<int16_t>(u16(in)) / 32768.0;
}
void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const auto wlen = std::polar(1.0, -2.0 * pi / len);
        for (size_t i = 0; i < n; i += len) {
            auto w = std::complex<double>(1, 0);
            for (size_t j = 0; j < len / 2; ++j) {
                const auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v; a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}
std::array<unsigned char, 3> colour(double db) {
    const double t = std::clamp((db + 100.0) / 100.0, 0.0, 1.0);
    // Palette sombre -> bleu -> cyan -> jaune -> blanc.
    const std::array<std::array<double, 3>, 5> p{{
        {{5, 7, 28}}, {{20, 34, 132}}, {{0, 189, 211}}, {{248, 216, 49}}, {{255, 255, 245}}
    }};
    const double pos = t * 4;
    const auto i = std::min<size_t>(3, static_cast<size_t>(pos));
    const double f = pos - i;
    return {static_cast<unsigned char>(p[i][0] * (1 - f) + p[i + 1][0] * f),
            static_cast<unsigned char>(p[i][1] * (1 - f) + p[i + 1][1] * f),
            static_cast<unsigned char>(p[i][2] * (1 - f) + p[i + 1][2] * f)};
}
void save_png(const fs::path& path, const std::vector<float>& pixels, unsigned width,
              unsigned height, unsigned rate, unsigned max_hz, double seconds) {
    std::unique_ptr<FILE, int (*)(FILE*)> file(std::fopen(path.string().c_str(), "wb"), &std::fclose);
    if (!file) throw std::runtime_error("Impossible d'ecrire " + path.string());
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) throw std::runtime_error("Creation PNG echouee");
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_write_struct(&png, nullptr); throw std::runtime_error("Creation PNG echouee"); }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        throw std::runtime_error("Ecriture PNG echouee");
    }
    png_init_io(png, file.get());
    png_set_IHDR(png, info, width, height, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    std::string desc = "Temps 0.." + std::to_string(seconds) + " s (horizontal); frequence 0.." +
                       std::to_string(max_hz) + " Hz (vertical, 0 en bas); " +
                       std::to_string(rate) + " Hz d'echantillonnage; couleurs -100..0 dBFS";
    png_text meta{}; meta.compression = PNG_TEXT_COMPRESSION_NONE;
    meta.key = const_cast<char*>("Description"); meta.text = desc.data();
    png_set_text(png, info, &meta, 1);
    png_write_info(png, info);
    std::vector<unsigned char> row(width * 3);
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            const auto c = colour(pixels[(height - 1 - y) * width + x]);
            for (unsigned k = 0; k < 3; ++k) row[3 * x + k] = c[k];
        }
        png_write_row(png, row.data());
    }
    png_write_end(png, info);
    png_destroy_write_struct(&png, &info);
}
} // namespace

void validate_options(const AnalysisOptions& o) {
    if (o.fft_size < 256 || o.fft_size > 16384 || (o.fft_size & (o.fft_size - 1)) ||
        o.hop == 0 || o.hop > o.fft_size)
        throw std::runtime_error("FFT : puissance de 2 entre 256 et 16384; hop entre 1 et fft");
}

void analyze_wav(const fs::path& file, const fs::path& dir, const AnalysisOptions& opts) {
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("Impossible d'ouvrir " + file.string());
    const Wav wav = read_header(in);
    fs::create_directories(dir);
    const unsigned max_hz = opts.max_hz ? std::min(opts.max_hz, wav.rate / 2) : wav.rate / 2;
    const unsigned bins = std::min<unsigned>(opts.fft_size / 2, std::max(1u, unsigned(double(max_hz) * opts.fft_size / wav.rate)));
    const unsigned height = std::min(900u, bins);
    const uint64_t frames = wav.samples < opts.fft_size ? 1 : 1 + (wav.samples - opts.fft_size) / opts.hop;
    const unsigned width = static_cast<unsigned>(std::min<uint64_t>(1600, frames));
    std::vector<float> pixels(size_t(width) * height, -100.0f);

    // Les niveaux sont mesures sur le PCM brut, independamment de la FFT.
    std::ofstream levels(dir / "levels.csv");
    if (!levels) throw std::runtime_error("Impossible d'ecrire levels.csv");
    levels << "time_s,rms_dbfs,peak_dbfs,clipped_samples\n";
    const uint64_t block = std::max<uint64_t>(1, wav.rate / 10);
    double power = 0, peak = 0;
    uint64_t clipped = 0;
    for (uint64_t i = 0; i < wav.samples; ++i) {
        const double x = sample(in);
        power += x * x; peak = std::max(peak, std::abs(x));
        if (std::abs(x) >= 32767.0 / 32768.0) ++clipped;
        if ((i + 1) % block == 0 || i + 1 == wav.samples) {
            const uint64_t count = (i % block) + 1;
            const auto db = [](double x) { return 20.0 * std::log10(std::max(x, 1e-10)); };
            levels << std::fixed << std::setprecision(6) << double(i + 1) / wav.rate << ','
                   << db(std::sqrt(power / count)) << ',' << db(peak) << ',' << clipped << '\n';
            power = 0; peak = 0; clipped = 0;
        }
    }

    in.clear(); in.seekg(wav.data_at);
    const unsigned n = opts.fft_size;
    std::vector<double> window(n), hann(n);
    double window_sum = 0;
    for (unsigned i = 0; i < n; ++i) { hann[i] = 0.5 - 0.5 * std::cos(2 * pi * i / (n - 1)); window_sum += hann[i]; }
    for (uint64_t i = 0; i < std::min<uint64_t>(n, wav.samples); ++i) window[i] = sample(in);
    std::vector<std::complex<double>> spectrum(n);
    std::ofstream peaks(dir / "spectral_peaks.csv");
    if (!peaks) throw std::runtime_error("Impossible d'ecrire spectral_peaks.csv");
    peaks << "time_s,peak_hz,peak_dbfs\n";
    for (uint64_t frame = 0; frame < frames; ++frame) {
        for (unsigned i = 0; i < n; ++i) spectrum[i] = window[i] * hann[i];
        fft(spectrum);
        const unsigned x = std::min<unsigned>(width - 1, frame * width / frames);
        double best_db = -200;
        unsigned best_bin = 0;
        for (unsigned bin = 0; bin <= bins; ++bin) {
            const double amplitude = std::abs(spectrum[bin]) * 2.0 / window_sum;
            const double db = 20.0 * std::log10(std::max(amplitude, 1e-10));
            if (db > best_db) { best_db = db; best_bin = bin; }
            const unsigned y = std::min<unsigned>(height - 1, uint64_t(bin) * height / (bins + 1));
            pixels[size_t(y) * width + x] = std::max(pixels[size_t(y) * width + x], float(db));
        }
        peaks << std::fixed << std::setprecision(6) << double(frame * opts.hop) / wav.rate << ','
              << double(best_bin) * wav.rate / n << ',' << best_db << '\n';
        if (frame + 1 == frames) break;
        std::move(window.begin() + opts.hop, window.end(), window.begin());
        const uint64_t first_new = (frame * opts.hop) + n;
        for (unsigned i = 0; i < opts.hop; ++i) {
            const uint64_t idx = first_new + i;
            window[n - opts.hop + i] = idx < wav.samples ? sample(in) : 0.0;
        }
    }
    save_png(dir / "spectrogram.png", pixels, width, height, wav.rate, max_hz, double(wav.samples) / wav.rate);
    std::ofstream info(dir / "analysis.txt");
    info << "Fichier : " << fs::absolute(file) << "\n"
         << "Frequence echantillonnage : " << wav.rate << " Hz\n"
         << "Echantillons : " << wav.samples << "\n"
         << "Duree : " << std::fixed << std::setprecision(6) << double(wav.samples) / wav.rate << " s\n"
         << "FFT : " << n << " echantillons; pas : " << opts.hop << " echantillons; fenetre Hann\n"
         << "Spectrogramme : 0.." << max_hz << " Hz (bas vers haut), 0.."
         << double(wav.samples) / wav.rate << " s (gauche vers droite), -100..0 dBFS\n"
         << "Chaque pixel contient le maximum des trames et bins agreges dans sa case.\n"
         << "La calibration acoustique (Pa ou dB re 1 uPa) n'est pas appliquee.\n";
    std::cout << "Analyse : " << fs::absolute(dir) << "\n";
}
