#pragma once
#include <cstdint>
#include <fstream>

struct Wav {
    unsigned rate = 0;
    uint64_t samples = 0;
    std::streampos data_at{};
};
Wav read_header(std::ifstream& in);
double sample(std::istream& in);
void header(std::ostream& out, unsigned rate, uint32_t bytes);
void put16(std::ostream& out, uint16_t value);
