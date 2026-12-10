#include "wav_io.hpp"
#include <stdexcept>
#include <string>

static uint16_t u16(std::istream& in) {
    unsigned char b[2]; if (!in.read(reinterpret_cast<char*>(b), 2)) throw std::runtime_error("WAV tronque");
    return static_cast<uint16_t>(b[0] | b[1] << 8);
}
static uint32_t u32(std::istream& in) {
    unsigned char b[4]; if (!in.read(reinterpret_cast<char*>(b), 4)) throw std::runtime_error("WAV tronque");
    return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
}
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
void put16(std::ostream& out, uint16_t v) {
    const char bytes[2] = {static_cast<char>(v), static_cast<char>(v >> 8)};
    out.write(bytes, 2);
}
static void put32(std::ostream& out, uint32_t v) {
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
