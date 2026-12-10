#pragma once
#include <complex>
#include <functional>
#include <vector>

namespace acoustic {
using Complex = std::complex<double>;
struct Medium {
    double density, speed;
    double impedance() const { return density * speed; }
};
struct Layer {
    Medium medium;
    double metres;
};
struct Wall {
    Medium water, air;
    std::vector<Layer> layers;
    double gap;
    Complex pressure(double hz) const;
};

// Pressure samples stay in relative units; recording gain is applied only at export.
struct Filter {
    static constexpr size_t length = 16384;
    static constexpr size_t origin = length / 4;
    std::vector<double> impulse;
    std::vector<Complex> spectrum;
    Filter(const Wall& wall, unsigned rate);
    void process(size_t count, const std::function<double()>& read,
                 const std::function<void(double)>& write) const;
};
} // namespace acoustic
