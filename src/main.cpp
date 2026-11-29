#include <alsa/asoundlib.h>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

int main(int argc, char** argv) {
    const char* device = argc > 1 ? argv[1] : "plughw:2,0";
    constexpr unsigned rate = 384000;
    constexpr unsigned frames_per_block = 3840; // 10 ms

    snd_pcm_t* input = nullptr;
    int err = snd_pcm_open(&input, device, SND_PCM_STREAM_CAPTURE, 0);
    if (err < 0) {
        std::cerr << "Ouverture impossible : " << snd_strerror(err) << '\n';
        return 1;
    }

    err = snd_pcm_set_params(input, SND_PCM_FORMAT_S16_LE,
                             SND_PCM_ACCESS_RW_INTERLEAVED,
                             1, rate, 1, 100000);
    if (err < 0) {
        std::cerr << "Configuration impossible : " << snd_strerror(err) << '\n';
        snd_pcm_close(input);
        return 1;
    }

    std::vector<int16_t> samples(frames_per_block);
    std::cout << "Capture de " << device << " à 384 kHz. Ctrl+C pour arrêter.\n";

    unsigned block_count = 0;
    while (true) {
        const auto count = snd_pcm_readi(input, samples.data(), samples.size());
        if (count < 0) {
            err = snd_pcm_recover(input, static_cast<int>(count), 1);
            if (err < 0) {
                std::cerr << "Erreur de capture : " << snd_strerror(err) << '\n';
                break;
            }
            continue;
        }
        if (count == 0) continue;

        double sum_squares = 0.0;
        for (snd_pcm_sframes_t i = 0; i < count; ++i) {
            const double x = samples[i] / 32768.0;
            sum_squares += x * x;
        }

        if (++block_count % 10 == 0) {
            const double rms = std::sqrt(sum_squares / count);
            std::cout << "\rNiveau RMS : " << rms << "   " << std::flush;
        }
    }

    snd_pcm_close(input);
    return 1;
}
