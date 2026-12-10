#include "simulation/transmission.hpp"
#include "spectrum.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace acoustic;
void check(bool valid) {
    if (!valid)
        throw std::runtime_error("Échec du test de transmission");
}

int main() {
    const Medium water{1000, 1500}, air{1.2, 343}, glass{2500, 5600};
    Wall wall{water, air, {}, 0};
    const double a = water.impedance(), b = air.impedance(), z = glass.impedance();
    check(std::abs(wall.pressure(5000) - 2 * b / (a + b)) < 1e-14);
    wall.layers = {{glass, .048}, {glass, .05}};
    for (int f = 0; f <= 180000; f += 137) {
        const double phase = 2 * spectrum_pi * f * .098 / glass.speed;
        const Complex expected = 2 * b / Complex((a + b) * cos(phase), (z + a * b / z) * sin(phase));
        check(std::abs(wall.pressure(f) / expected - 1.) < 1e-10);
        check(std::norm(wall.pressure(f)) * a / b <= 1.0000001);
    }
    wall.layers = {{glass, .048}, {{1100, 2000}, .002}, {glass, .048}};
    wall.gap = .002;
    const unsigned rate = 384000;
    Filter filter(wall, rate);
    for (int f : {0, 8000, 42400, 89000, 125000, 171000}) {
        Complex value = 0;
        for (size_t i = 0; i < Filter::length; ++i)
            value += filter.impulse[i] *
                     std::polar(1., -2 * spectrum_pi * f * (double(i) - Filter::origin) / rate);
        check(std::abs(value / wall.pressure(f) - 1.) < 1e-4);
    }
    size_t index = 0;
    std::vector<double> out;
    filter.process(
        2 * Filter::length + 31, [&] { return index++ == Filter::length - 1 ? 1. : 0.; },
        [&](double v) { out.push_back(v); });
    check(out.size() == index && index == 2 * Filter::length + 31);
    for (size_t i = 0; i < Filter::length; ++i)
        check(std::abs(out[Filter::length - 1 - Filter::origin + i] - filter.impulse[i]) < 1e-12);
    std::cout << "Interface, couche simple, réponse complexe et frontières de blocs validées\n";
}
