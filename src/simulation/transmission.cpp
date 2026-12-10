#include "transmission.hpp"
#include "spectrum.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace acoustic {
Complex Wall::pressure(double hz) const {
    // Propagate the boundary state (p_out = 1, v_out = 1/Z_air) back to the water.
    const double omega = 2 * spectrum_pi * hz;
    Complex p = 1, velocity = 1 / air.impedance();
    for (auto it = layers.rbegin(); it != layers.rend(); ++it) {
        const double z = it->medium.impedance();
        const double phase = omega * it->metres / it->medium.speed;
        const double c = std::cos(phase);
        const Complex s(0, std::sin(phase));
        const Complex prev = c * p + s * z * velocity;
        velocity = s * p / z + c * velocity;
        p = prev;
    }
    return 2.0 * std::polar(1.0, -omega * gap / air.speed) / (p + water.impedance() * velocity);
}

static void inverse(std::vector<Complex>& x) {
    for (auto& v : x)
        v = std::conj(v);
    fft(x);
    for (auto& v : x)
        v = std::conj(v) / static_cast<double>(x.size());
}

Filter::Filter(const Wall& wall, unsigned rate) : impulse(length), spectrum(2 * length) {
    std::vector<Complex> response(length);
    for (size_t i = 0; i <= length / 2; ++i) {
        const double fraction = 2.0 * i / length;
        // Smooth the transition at Nyquist for non-integer propagation delays.
        double taper = fraction <= .95 ? 1 : .5 + .5 * std::cos(spectrum_pi * (fraction - .95) / .05);
        response[i] = wall.pressure(double(i) * rate / length) * taper;
        if (i > 0)
            response[length - i] = std::conj(response[i]);
    }
    inverse(response);
    double edge = 0, power = 0;
    for (size_t i = 0; i < length; ++i) {
        const double v = response[(i + length - origin) % length].real();
        impulse[i] = v;
        spectrum[i] = v;
        power += v * v;
        if (i < 512 || i >= length - 512)
            edge += v * v;
    }
    if (!std::isfinite(power) || power <= 0 || edge > 1e-7 * power)
        throw std::runtime_error("Réponse trop longue ou instable pour la fenêtre de convolution");
    fft(spectrum);
}

void Filter::process(size_t count, const std::function<double()>& read,
                     const std::function<void(double)>& write) const {
    // Linear convolution by overlap-add. Compensate only for the FFT origin.
    std::vector<Complex> block(2 * length);
    std::vector<double> overlap(length);
    for (size_t pos = 0; pos < count + origin; pos += length) {
        std::fill(block.begin(), block.end(), 0.);
        for (size_t i = 0; i < length && pos + i < count; ++i)
            block[i] = read();
        fft(block);
        for (size_t i = 0; i < block.size(); ++i)
            block[i] *= spectrum[i];
        inverse(block);
        for (size_t i = 0; i < length && pos + i < count + origin; ++i) {
            if (pos + i >= origin)
                write(block[i].real() + overlap[i]);
            overlap[i] = block[length + i].real();
        }
    }
}
} // namespace acoustic
