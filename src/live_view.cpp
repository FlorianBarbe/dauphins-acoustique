#include "live_view.hpp"
#include "spectrum.hpp"
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <thread>
#include <utility>

LiveSpectrogram::LiveSpectrogram(unsigned rate, AnalysisOptions o, double seconds,
                                 unsigned width, unsigned height)
    : rate_(rate), fft_size_(o.fft_size), hop_(o.hop),
      max_bin_(std::min(o.fft_size / 2, static_cast<unsigned>(
          double(o.max_hz ? std::min(o.max_hz, rate / 2) : rate / 2) * o.fft_size / rate))),
      max_hz_(o.max_hz ? std::min(o.max_hz, rate / 2) : rate / 2),
      width_(width), height_(height), column_samples_(double(rate) * seconds / width),
      window_sum_(0), pixels_(size_t(width) * height, -100.0f) {
    validate_options(o);
    if (width < 2 || height < 2 || seconds < 0.1) throw std::runtime_error("Dimensions de vue invalides");
    for (unsigned i = 0; i < fft_size_; ++i) {
        hann_.push_back(0.5 - 0.5 * std::cos(2 * spectrum_pi * i / (fft_size_ - 1)));
        window_sum_ += hann_.back();
    }
}

void LiveSpectrogram::push(const int16_t* samples, size_t count) {
    pending_.reserve(pending_.size() + count);
    for (size_t i = 0; i < count; ++i) pending_.push_back(samples[i] / 32768.0);
    std::vector<std::complex<double>> spectrum(fft_size_);
    while (pending_.size() >= fft_size_) {
        for (unsigned i = 0; i < fft_size_; ++i) spectrum[i] = pending_[i] * hann_[i];
        fft(spectrum);
        const uint64_t column = static_cast<uint64_t>(frame_start_ / column_samples_);
        {
            std::lock_guard lock(mutex_);
            if (!has_column_ || column > newest_column_) {
                const uint64_t first = has_column_ ? newest_column_ + 1 : column;
                if (column - first >= width_) std::fill(pixels_.begin(), pixels_.end(), -100.0f);
                else for (uint64_t c = first; c <= column; ++c)
                    for (unsigned y = 0; y < height_; ++y) pixels_[size_t(y) * width_ + c % width_] = -100.0f;
                newest_column_ = column;
                has_column_ = true;
            }
            const unsigned x = static_cast<unsigned>(column % width_);
            for (unsigned bin = 0; bin <= max_bin_; ++bin) {
                const double amplitude = std::abs(spectrum[bin]) * 2.0 / window_sum_;
                const float db = static_cast<float>(20.0 * std::log10(std::max(amplitude, 1e-10)));
                const unsigned y = std::min(height_ - 1, static_cast<unsigned>(
                    uint64_t(bin) * height_ / (max_bin_ + 1)));
                float& cell = pixels_[size_t(y) * width_ + x];
                cell = std::max(cell, db);
            }
        }
        pending_.erase(pending_.begin(), pending_.begin() + hop_);
        frame_start_ += hop_;
    }
}

void LiveSpectrogram::set_levels(double rms, double peak) {
    std::lock_guard lock(mutex_);
    rms_dbfs_ = rms; peak_dbfs_ = peak;
}

LiveFrame LiveSpectrogram::snapshot() const {
    std::lock_guard lock(mutex_);
    LiveFrame result{width_, height_, max_hz_, rms_dbfs_, peak_dbfs_, {}};
    result.dbfs.resize(pixels_.size(), -100.0f);
    if (has_column_) {
        const unsigned oldest = static_cast<unsigned>((newest_column_ + 1) % width_);
        for (unsigned y = 0; y < height_; ++y)
            for (unsigned x = 0; x < width_; ++x)
                result.dbfs[size_t(y) * width_ + x] = pixels_[size_t(y) * width_ + (oldest + x) % width_];
    }
    return result;
}

namespace {
constexpr int panel_margin = 65;
unsigned long channel(unsigned char value, unsigned long mask) {
    if (!mask) return 0;
    const unsigned shift = std::countr_zero(mask);
    const unsigned bits = std::popcount(mask);
    return ((static_cast<unsigned long>(value) * ((1ul << bits) - 1) + 127) / 255 << shift) & mask;
}
unsigned long pixel(Visual* visual, const std::array<unsigned char, 3>& rgb) {
    return channel(rgb[0], visual->red_mask) | channel(rgb[1], visual->green_mask) |
           channel(rgb[2], visual->blue_mask);
}
} // namespace

struct LiveView::Impl {
    Display* display = nullptr;
    Window window = 0;
    GC gc = nullptr;
    XImage* image = nullptr;
    Atom wm_delete = 0;
    std::vector<std::string> names;
    std::vector<std::unique_ptr<LiveSpectrogram>> spectra;
    double window_seconds;
    int panel_width, panel_height, panel_stride, width, height = 0;

    Impl(const std::vector<std::pair<std::string, unsigned>>& sources,
         AnalysisOptions opts, double seconds, unsigned requested_width, unsigned requested_height)
         : window_seconds(seconds), panel_width(static_cast<int>(requested_width)),
           panel_height(static_cast<int>(requested_height)),
           panel_stride(panel_height + panel_margin), width(panel_width + 155) {
        if (sources.empty()) throw std::runtime_error("Aucune source pour la fenetre");
        for (const auto& [name, rate] : sources) {
            names.push_back(name);
            spectra.emplace_back(std::make_unique<LiveSpectrogram>(rate, opts, seconds,
                                                                    panel_width, panel_height));
        }
        display = XOpenDisplay(nullptr);
        if (!display) throw std::runtime_error("Impossible d'ouvrir la fenetre X11 (verifier DISPLAY)");
        height = static_cast<int>(sources.size()) * panel_stride + 20;
        const int screen = DefaultScreen(display);
        window = XCreateSimpleWindow(display, RootWindow(display, screen),
                                     80, 60, width, height, 0,
                                     BlackPixel(display, screen), BlackPixel(display, screen));
        XStoreName(display, window, "Dauphins acoustique - spectrogrammes en direct");
        XSelectInput(display, window, ExposureMask | StructureNotifyMask | KeyPressMask);
        wm_delete = XInternAtom(display, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(display, window, &wm_delete, 1);
        XSizeHints hints{};
        hints.flags = PMinSize | PMaxSize;
        hints.min_width = hints.max_width = width;
        hints.min_height = hints.max_height = height;
        XSetWMNormalHints(display, window, &hints);
        gc = XCreateGC(display, window, 0, nullptr);
        image = XCreateImage(display, DefaultVisual(display, screen),
                             DefaultDepth(display, screen), ZPixmap, 0, nullptr,
                             panel_width, panel_height, 32, 0);
        if (!image) throw std::runtime_error("Creation de l'image X11 echouee");
        image->data = static_cast<char*>(std::malloc(size_t(image->bytes_per_line) * image->height));
        if (!image->data) throw std::runtime_error("Allocation de l'image X11 echouee");
        XMapWindow(display, window);
    }
    ~Impl() {
        if (image) XDestroyImage(image);
        if (display) {
            if (gc) XFreeGC(display, gc);
            if (window) XDestroyWindow(display, window);
            XCloseDisplay(display);
        }
    }
    void draw() {
        const int screen = DefaultScreen(display);
        XSetForeground(display, gc, BlackPixel(display, screen));
        XFillRectangle(display, window, gc, 0, 0, width, height);
        Visual* visual = DefaultVisual(display, screen);
        XSetForeground(display, gc, WhitePixel(display, screen));
        for (size_t s = 0; s < spectra.size(); ++s) {
            const LiveFrame frame = spectra[s]->snapshot();
            const int top = static_cast<int>(s) * panel_stride + 28;
            const std::string title = names[s] + "  |  " + std::to_string(frame.max_hz / 1000.0) +
                " kHz max  |  RMS " + std::to_string(static_cast<int>(frame.rms_dbfs)) +
                " dBFS  |  crete " + std::to_string(static_cast<int>(frame.peak_dbfs)) + " dBFS";
            XDrawString(display, window, gc, 80, top - 8, title.c_str(), static_cast<int>(title.size()));
            for (unsigned y = 0; y < frame.height; ++y)
                for (unsigned x = 0; x < frame.width; ++x)
                    XPutPixel(image, x, y, pixel(visual,
                        colour(frame.dbfs[size_t(frame.height - 1 - y) * frame.width + x])));
            XPutImage(display, window, gc, image, 80, top, 0, 0, panel_width, panel_height);
            const std::string freq = std::to_string(frame.max_hz / 1000) + " kHz";
            XDrawString(display, window, gc, 13, top + 12, freq.c_str(), static_cast<int>(freq.size()));
            XDrawString(display, window, gc, 18, top + panel_height - 2, "0 Hz", 4);
            const std::string past = "-" + std::to_string(static_cast<int>(window_seconds)) + " s";
            XDrawString(display, window, gc, 80, top + panel_height + 20, past.c_str(), static_cast<int>(past.size()));
            XDrawString(display, window, gc, 80 + panel_width - 44, top + panel_height + 20, "maintenant", 9);
        }
        XFlush(display);
    }
};

LiveView::LiveView(const std::vector<std::pair<std::string, unsigned>>& sources,
                   AnalysisOptions opts, double seconds, unsigned width, unsigned height)
    : impl_(std::make_unique<Impl>(sources, opts, seconds, width, height)) {}
LiveView::~LiveView() = default;
void LiveView::push(size_t i, const int16_t* samples, size_t n) { impl_->spectra.at(i)->push(samples, n); }
void LiveView::set_levels(size_t i, double rms, double peak) { impl_->spectra.at(i)->set_levels(rms, peak); }
void LiveView::show(std::atomic<bool>& stop, const std::atomic<unsigned>& active) {
    while (!stop && active > 0) {
        while (XPending(impl_->display)) {
            XEvent event{};
            XNextEvent(impl_->display, &event);
            if (event.type == ClientMessage && static_cast<Atom>(event.xclient.data.l[0]) == impl_->wm_delete)
                stop = true;
            if (event.type == KeyPress) {
                const KeySym key = XLookupKeysym(&event.xkey, 0);
                if (key == XK_Escape || key == XK_q) stop = true;
            }
        }
        if (stop) break;
        impl_->draw();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}
