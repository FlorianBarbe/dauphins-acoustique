#include "click_detector.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
namespace {
constexpr double pi = 3.14159265358979323846;
struct Biquad {
    double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    Biquad(double frequency, unsigned rate, bool highpass) {
        const double w = 2.0 * pi * frequency / rate;
        const double cosine = std::cos(w), sine = std::sin(w);
        const double alpha = sine / std::sqrt(2.0);
        const double a0 = 1.0 + alpha;
        b0 = ((highpass ? 1.0 + cosine : 1.0 - cosine) / 2.0) / a0;
        b1 = (highpass ? -(1.0 + cosine) : 1.0 - cosine) / a0;
        b2 = b0;
        a1 = -2.0 * cosine / a0;
        a2 = (1.0 - alpha) / a0;
    }
    double process(double x) {
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};
uint16_t read16(std::istream& in) {
    unsigned char bytes[2];
    if (!in.read(reinterpret_cast<char*>(bytes), 2)) throw std::runtime_error("PCM tronque pendant la detection");
    return static_cast<uint16_t>(bytes[0] | bytes[1] << 8);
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
void impulse_wav(const fs::path& path, uint64_t samples, unsigned rate,
                 const std::vector<uint64_t>& peaks) {
    if (samples > (UINT32_MAX - 36u) / 2u) throw std::runtime_error("Vecteur d'impulsions trop long pour RIFF WAV");
    std::fstream out(path, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
    if (!out) throw std::runtime_error("Impossible d'ecrire " + path.string());
    out.write("RIFF", 4); put32(out, static_cast<uint32_t>(samples * 2 + 36));
    out.write("WAVEfmt ", 8); put32(out, 16); put16(out, 1); put16(out, 1);
    put32(out, rate); put32(out, rate * 2); put16(out, 2); put16(out, 16);
    out.write("data", 4); put32(out, static_cast<uint32_t>(samples * 2));
    constexpr std::array<char, 8192> zeros{};
    uint64_t remaining = samples * 2;
    while (remaining) {
        const auto n = static_cast<std::streamsize>(std::min<uint64_t>(remaining, zeros.size()));
        out.write(zeros.data(), n);
        remaining -= static_cast<uint64_t>(n);
    }
    for (const auto peak : peaks) {
        out.seekp(44 + static_cast<std::streamoff>(peak * 2));
        put16(out, 32767);
    }
    if (!out) throw std::runtime_error("Ecriture du vecteur d'impulsions echouee");
}
struct Candidate {
    uint64_t sample = 0;
    double peak_dbfs = 0, excess_db = 0, duration_ms = 0;
};
} // namespace

void detect_click_candidates(std::istream& pcm, uint64_t samples, unsigned rate,
                             const ClickOptions& o, const fs::path& dir) {
    const double high = o.high_hz > 0 ? o.high_hz : 0.45 * rate;
    if (o.low_hz <= 0 || high <= o.low_hz || high >= rate / 2.0 ||
        o.threshold_db < 3 || o.threshold_db > 60 ||
        o.min_peak_dbfs < -120 || o.min_peak_dbfs > 0 ||
        o.min_gap_ms < 0.1 || o.min_gap_ms > 100)
        throw std::runtime_error("Parametres du detecteur incompatibles avec la frequence du WAV");
    Biquad highpass(o.low_hz, rate, true), lowpass(high, rate, false);
    const unsigned short_n = std::max(2u, static_cast<unsigned>(std::lround(rate * 0.00025)));
    const uint64_t warmup = std::min<uint64_t>(rate / 20, samples / 4);
    const uint64_t max_length = std::max<uint64_t>(short_n, rate / 200); // 5 ms
    const uint64_t gap = std::max<uint64_t>(1, std::lround(rate * o.min_gap_ms / 1000.0));
    const double noise_alpha = 1.0 / std::max(1.0, rate * 0.05); // 50 ms
    const double on_ratio = std::pow(10.0, o.threshold_db / 10.0);
    const double off_ratio = std::pow(10.0, std::max(3.0, o.threshold_db - 6.0) / 10.0);
    const double min_peak = std::pow(10.0, o.min_peak_dbfs / 20.0);
    std::vector<double> squared(short_n, 0.0);
    double sum = 0, noise = 1e-9;
    bool active = false;
    uint64_t start = 0, last_above = 0, peak_at = 0, below = 0;
    double peak_amplitude = 0, peak_energy = 0, reference_noise = 1e-9;
    std::vector<Candidate> candidates;
    auto finish = [&] {
        const double ms = double(last_above - start + 1) * 1000.0 / rate;
        if (ms >= 0.04 && ms <= 5.0 && peak_amplitude >= min_peak) {
            Candidate candidate{peak_at,
                20.0 * std::log10(std::max(peak_amplitude, 1e-10)),
                10.0 * std::log10(std::max(peak_energy / reference_noise, 1e-10)), ms};
            if (!candidates.empty() && candidate.sample - candidates.back().sample < gap) {
                if (candidate.peak_dbfs > candidates.back().peak_dbfs) candidates.back() = candidate;
            } else candidates.push_back(candidate);
        }
        active = false;
        below = 0;
    };
    for (uint64_t i = 0; i < samples; ++i) {
        const double x = static_cast<int16_t>(read16(pcm)) / 32768.0;
        const double y = lowpass.process(highpass.process(x));
        const double energy = y * y;
        const auto ring = static_cast<size_t>(i % short_n);
        sum += energy - squared[ring];
        squared[ring] = energy;
        const double short_energy = std::max(0.0, sum / std::min<uint64_t>(i + 1, short_n));
        if (i < warmup) { noise += noise_alpha * (short_energy - noise); continue; }
        if (!active) {
            if (short_energy > std::max(noise, 1e-12) * on_ratio &&
                std::abs(y) >= min_peak / 2.0) {
                active = true;
                start = last_above = peak_at = i;
                peak_amplitude = std::abs(y);
                peak_energy = short_energy;
                reference_noise = std::max(noise, 1e-12);
                below = 0;
            } else noise += noise_alpha * (short_energy - noise);
            continue;
        }
        if (std::abs(y) > peak_amplitude) {
            peak_amplitude = std::abs(y);
            peak_at = i;
        }
        peak_energy = std::max(peak_energy, short_energy);
        if (short_energy >= std::max(reference_noise, 1e-12) * off_ratio) {
            last_above = i;
            below = 0;
        } else ++below;
        if (below >= short_n || i - start >= max_length) {
            const bool too_long = i - start >= max_length;
            finish();
            if (too_long) noise = std::max(noise, short_energy);
        }
    }
    if (active) finish();
    fs::create_directories(dir);
    std::ofstream csv(dir / "click_candidates.csv");
    if (!csv) throw std::runtime_error("Impossible d'ecrire click_candidates.csv");
    csv << "sample_index,time_s,peak_dbfs,excess_db,duration_ms\n";
    std::vector<uint64_t> indices;
    indices.reserve(candidates.size());
    for (const auto& candidate : candidates) {
        indices.push_back(candidate.sample);
        csv << candidate.sample << ',' << std::fixed << std::setprecision(8)
            << double(candidate.sample) / rate << ',' << candidate.peak_dbfs
            << ',' << candidate.excess_db << ',' << candidate.duration_ms << '\n';
    }
    impulse_wav(dir / "impulses.wav", samples, rate, indices);
    std::ofstream notes(dir / "click_detector.txt");
    notes << "Candidats transitoires : " << candidates.size() << "\n"
          << "Bande de declenchement : " << o.low_hz << ".." << high << " Hz\n"
          << "Seuil au-dessus du bruit : " << o.threshold_db << " dB\n"
          << "Pic minimal filtre : " << o.min_peak_dbfs << " dBFS\n"
          << "Distance minimale entre pics : " << o.min_gap_ms << " ms\n"
          << "Convolution de l'energie sur " << short_n << " echantillons (0,25 ms environ) ; "
          << "fond adapte sur 50 ms ; evenement de 0,04..5 ms.\n"
          << "Chaque echantillon non nul de impulses.wav represente un candidat, pas un son de dauphin confirme.\n";
}
