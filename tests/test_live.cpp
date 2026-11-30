#include "live_view.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

double strongest_frequency(LiveSpectrogram& view) {
    const auto image = view.snapshot();
    const auto it = std::max_element(image.dbfs.begin(), image.dbfs.end());
    if (it == image.dbfs.end() || *it < -15.0f) {
        std::cerr << "Signal absent du spectrogramme direct\n";
        std::exit(1);
    }
    const size_t index = static_cast<size_t>(it - image.dbfs.begin());
    return double(index / image.width) * image.max_hz / image.height;
}
double strongest_fft_frequency(LiveSpectrogram& view) {
    const auto image = view.snapshot();
    const auto it = std::max_element(image.fft_dbfs.begin(), image.fft_dbfs.end());
    if (it == image.fft_dbfs.end() || *it < -15.0f) {
        std::cerr << "Module FFT absent\n";
        std::exit(1);
    }
    return double(it - image.fft_dbfs.begin()) * image.bin_hz;
}

void send_tone(LiveSpectrogram& view, unsigned rate, double hz) {
    constexpr double pi = 3.14159265358979323846;
    std::vector<int16_t> samples(480);
    for (unsigned offset = 0; offset < rate; offset += samples.size()) {
        for (size_t i = 0; i < samples.size(); ++i)
            samples[i] = static_cast<int16_t>(12000 * std::sin(2 * pi * hz * (offset + i) / rate));
        view.push(samples.data(), samples.size());
    }
}
int main() {
    LiveSpectrogram a(48000, AnalysisOptions{}, 2.0);
    LiveSpectrogram b(48000, AnalysisOptions{}, 2.0);
    send_tone(a, 48000, 8000);
    send_tone(b, 48000, 2000);
    if (std::abs(strongest_frequency(a) - 8000) > 300 ||
        std::abs(strongest_frequency(b) - 2000) > 300 ||
        std::abs(strongest_fft_frequency(a) - 8000) > 20 ||
        std::abs(strongest_fft_frequency(b) - 2000) > 20) {
        std::cerr << "Frequence du spectrogramme direct incorrecte\n";
        return 1;
    }
    return 0;
}
