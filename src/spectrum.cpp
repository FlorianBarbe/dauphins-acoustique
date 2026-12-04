#include "spectrum.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const auto wlen = std::polar(1.0, -2.0 * spectrum_pi / len);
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
    const std::array<std::array<double, 3>, 5> palette{{
        {{5, 7, 28}}, {{20, 34, 132}}, {{0, 189, 211}},
        {{248, 216, 49}}, {{255, 255, 245}}
    }};
    const double pos = t * 4;
    const auto i = std::min<size_t>(3, static_cast<size_t>(pos));
    const double f = pos - i;
    return {static_cast<unsigned char>(palette[i][0] * (1 - f) + palette[i + 1][0] * f),
            static_cast<unsigned char>(palette[i][1] * (1 - f) + palette[i + 1][1] * f),
            static_cast<unsigned char>(palette[i][2] * (1 - f) + palette[i + 1][2] * f)};
}
