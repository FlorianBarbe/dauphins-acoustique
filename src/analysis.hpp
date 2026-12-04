#pragma once
#include "click_detector.hpp"
#include <filesystem>

struct AnalysisOptions {
    unsigned fft_size = 4096;
    unsigned hop = 1024;
    unsigned max_hz = 0; // 0 = Nyquist
};

void validate_options(const AnalysisOptions& opts);
void analyze_wav(const std::filesystem::path& wav,
                 const std::filesystem::path& output_dir,
                 const AnalysisOptions& opts,
                 const ClickOptions& clicks = {});
