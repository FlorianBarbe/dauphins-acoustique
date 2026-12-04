#pragma once
#include <cstdint>
#include <filesystem>
#include <istream>

struct ClickOptions {
    bool enabled = false;
    double low_hz = 5000.0;
    double high_hz = 0.0; // 0 = 90 % de Nyquist
    double threshold_db = 12.0;
    double min_peak_dbfs = -70.0;
    double min_gap_ms = 1.0;
};

// Lit exactement `samples` échantillons PCM mono 16 bits depuis la position courante.
// Le CSV contient des pics candidats ; le WAV est le vecteur d'impulsions dense associé.
void detect_click_candidates(std::istream& pcm, uint64_t samples, unsigned rate,
                             const ClickOptions& options,
                             const std::filesystem::path& output_dir);
