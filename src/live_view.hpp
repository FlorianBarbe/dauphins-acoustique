#pragma once
#include "analysis.hpp"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct LiveFrame {
    unsigned width = 0, height = 0, max_hz = 0;
    double bin_hz = 0;
    double rms_dbfs = -200, peak_dbfs = -200;
    std::vector<float> dbfs; // row 0 = basses fréquences ; gauche = ancien
    std::vector<float> fft_dbfs; // module de la dernière FFT, bin 0..max_hz
};

class LiveSpectrogram {
public:
    LiveSpectrogram(unsigned rate, AnalysisOptions options, double window_seconds,
                    unsigned width = 720, unsigned height = 180);
    void push(const int16_t* samples, size_t count); // un seul producteur par source
    void set_levels(double rms_dbfs, double peak_dbfs);
    LiveFrame snapshot() const;
private:
    unsigned rate_, fft_size_, hop_, max_bin_, max_hz_, width_, height_;
    double column_samples_, window_sum_;
    uint64_t frame_start_ = 0, newest_column_ = 0;
    bool has_column_ = false;
    std::vector<double> pending_, hann_;
    mutable std::mutex mutex_;
    std::vector<float> pixels_; // tampon circulaire
    std::vector<float> latest_fft_;
    double rms_dbfs_ = -200, peak_dbfs_ = -200;
};

class LiveView {
public:
    LiveView(const std::vector<std::pair<std::string, unsigned>>& sources,
             AnalysisOptions options, double window_seconds,
             unsigned panel_width = 720, unsigned panel_height = 180);
    ~LiveView();
    void push(size_t index, const int16_t* samples, size_t count);
    void set_levels(size_t index, double rms_dbfs, double peak_dbfs);
    void show(std::atomic<bool>& stop_requested, const std::atomic<unsigned>& active);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
