#pragma once
#include <array>
#include <complex>
#include <vector>

constexpr double spectrum_pi = 3.14159265358979323846;
void fft(std::vector<std::complex<double>>& samples);
std::array<unsigned char, 3> colour(double dbfs);
