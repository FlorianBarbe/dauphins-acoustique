#include "comparison.hpp"
#include "spectrum.hpp"
#include "wav_io.hpp"
#include <QApplication>
#include <QBoxLayout>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPainter>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace {
QImage spectrogram(const std::vector<double>& x) {
    constexpr int n = 1024;
    const int width = std::clamp(int(x.size() / 128), 1, 1200);
    QImage img(width, n / 2, QImage::Format_RGB32);
    std::vector<acoustic::Complex> bins(n);
    std::vector<double> hann(n);
    for (int i = 0; i < n; ++i)
        hann[i] = .5 - .5 * cos(2 * spectrum_pi * i / (n - 1));
    for (int col = 0; col < width; ++col) {
        const int center = (col + .5) * x.size() / width;
        for (int i = 0; i < n; ++i) {
            const int pos = center + i - n / 2;
            bins[i] = pos >= 0 && pos < int(x.size()) ? x[pos] * hann[i] : 0.;
        }
        fft(bins);
        for (int k = 0; k < n / 2; ++k) {
            const auto rgb = colour(20 * log10(std::max(1e-10, 4 * std::abs(bins[k]) / (n - 1))));
            img.setPixel(col, n / 2 - 1 - k, qRgb(rgb[0], rgb[1], rgb[2]));
        }
    }
    return img;
}
} // namespace

QImage compare(const Scenario& setup, const std::vector<double>& input, unsigned rate, double start) {
    const auto& wall = setup.wall;
    acoustic::Filter filter(wall, rate);
    std::vector<double> output;
    output.reserve(input.size());
    size_t i = 0;
    double before = 0, after = 0;
    const double gain = std::pow(10., setup.gain / 20);
    filter.process(
        input.size(),
        [&] {
            double x = input[i++];
            before += x * x;
            return x;
        },
        [&](double y) {
            after += y * y;
            output.push_back(y * gain);
        });
    QImage image(1440, 940, QImage::Format_RGB32);
    image.fill(QColor("#0c1726"));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    auto label = [&](int x, int y, const QString& str, int size = 16, const char* color = "#b4c8dd") {
        QFont font("DejaVu Sans");
        font.setPixelSize(size);
        font.setBold(size >= 19);
        p.setFont(font);
        p.setPen(QColor(color));
        p.drawText(x, y, str);
    };
    label(42, 48, "Transmission à travers la vitre", 30, "#ffffff");
    label(42, 82,
          QString("%1   /   Onde plane normale   /   %2 kéch/s   /   Pression relative")
              .arg(setup.site)
              .arg(rate / 1000.),
          18);
    const bool saturated =
        std::any_of(input.begin(), input.end(), [](double x) { return std::abs(x) >= 32767. / 32768; });
    const QString ratio =
        before > 0 && after > 0 ? QString::number(10 * log10(after / before), 'f', 1) + " dB" : "indéfini";
    label(1020, 44, "Rapport RMS hors gain", 17);
    if (saturated)
        label(1020, 80, "Entrée à pleine échelle", 17, "#ff9b80");
    if (std::any_of(output.begin(), output.end(), [](double x) { return x >= 32767.5 / 32768 || x < -1.; }))
        label(1020, 115, "Saturation à l’export", 17, "#ff9b80");
    label(1270, 46, ratio, 24, "#57e6cc");
    QStringList layers;
    for (auto layer : wall.layers)
        layers << QString::number(layer.metres * 1000, 'g', 5);
    label(
        42, 119,
        QString("Hypothèse   %1 mm    •    Air   %2 mm    •    Micro idéal    •    Couleurs de −100 à 0 dBFS")
            .arg(layers.join(" / "))
            .arg(wall.gap * 1000),
        17, "#f1cb85");
    constexpr int left = 110, width = 1280;
    for (int panel = 0; panel < 2; ++panel) {
        const int y = 175 + panel * 251;
        label(left, y - 12,
              panel ? QString("Côté air    /    gain numérique %1 dB").arg(setup.gain)
                    : "Côté eau    /    WAV incident",
              19, "#ffffff");
        p.drawImage(QRect(left, y, width, 185), spectrogram(panel ? output : input));
        for (int j = 0; j <= 2; ++j)
            label(24, y + 6 + j * 90, QString::number((2 - j) * rate / 4000., 'g', 4), 15);
        label(23, y - 13, "kHz", 14);
        for (int j = 0; j <= 4; ++j)
            label(left + j * width / 4 - 24, y + 207,
                  QString::number(start + j * input.size() / (4. * rate), 'f', 3) + " s", 14);
    }
    for (int panel = 0; panel < 2; ++panel) {
        const int x = left + panel * 682, y = 705, w = 590, h = 165;
        label(x, y - 17, panel ? "Phase (°)" : "Rapport de pression (dB)", 19, "#ffffff");
        const int top = panel ? 180 : -40, bottom = panel ? -180 : -120;
        for (int j = 0; j <= 4; ++j) {
            p.setPen(QColor("#2b4259"));
            p.drawLine(x, y + j * h / 4, x + w, y + j * h / 4);
            label(x - 48, y + j * h / 4 + 5, QString::number(top + j * (bottom - top) / 4), 14);
            label(x + j * w / 4 - 12, y + h + 24, QString::number(j * rate / 8000., 'g', 4), 14);
        }
        label(x + w - 30, y + h + 49, "kHz", 14);
        QPointF prev;
        for (int j = 0; j <= w * 4; ++j) {
            auto t = wall.pressure(j * double(rate) / (8 * w));
            double v = panel ? std::arg(t) * 180 / spectrum_pi : 20 * log10(std::abs(t));
            QPointF next(x + j * .25, y + std::clamp((top - v) / (top - bottom), 0., 1.) * h);
            p.setPen(QPen(QColor(panel ? "#f1bc72" : "#57e6cc"), 2));
            if (j && (!panel || std::abs(next.y() - prev.y()) < h / 2.))
                p.drawLine(prev, next);
            prev = next;
        }
    }
    return image;
}

void preview(const Scenario& setup, const std::filesystem::path& input, double start) {
    std::ifstream in(input, std::ios::binary);
    const Wav wav = read_header(in);
    if (start * wav.rate >= wav.samples || wav.rate > 1000000)
        throw std::runtime_error("Début de fenêtre ou fréquence WAV hors limites");
    QWidget window;
    window.setWindowTitle("Dauphins • Simulation du vitrage");
    auto layout = new QVBoxLayout(&window);
    auto controls = new QHBoxLayout;
    layout->addLayout(controls);
    auto spin = [&](QString label, double value, double low, double high, double step) {
        controls->addWidget(new QLabel(label));
        auto box = new QDoubleSpinBox;
        box->setRange(low, high);
        box->setSingleStep(step);
        box->setValue(value);
        box->setKeyboardTracking(false);
        controls->addWidget(box);
        return box;
    };
    auto time = spin("Début (s)", start, 0, std::floor((wav.samples - 1) * 100. / wav.rate) / 100, .25);
    auto gap = spin("Air (mm)", setup.wall.gap * 1000, 0, 100, .5);
    auto gain = spin("Gain (dB)", setup.gain, -60, 120, 1);
    auto layers = setup.wall.layers;
    const double total = 1000 * (layers[0].metres + layers[1].metres + layers[2].metres);
    auto film = spin("Film (mm)", layers[1].metres * 1000, .01, total - .02, .25);
    auto speed = spin("Film (m/s)", layers[1].medium.speed, 500, 8000, 100);
    auto canvas = new QLabel;
    canvas->setAlignment(Qt::AlignCenter);
    layout->addWidget(canvas);
    QTimer timer;
    timer.setSingleShot(true);
    auto update = [&] {
        try {
            Scenario current = setup;
            current.wall.gap = gap->value() / 1000;
            current.gain = gain->value();
            auto& stack = current.wall.layers;
            const double scale = (total - film->value()) / (1000 * (layers[0].metres + layers[2].metres));
            stack[0].metres *= scale;
            stack[2].metres *= scale;
            stack[1].metres = film->value() / 1000;
            stack[1].medium.speed = speed->value();
            const uint64_t first = std::llround(time->value() * wav.rate);
            in.clear();
            in.seekg(wav.data_at + std::streamoff(2 * first));
            std::vector<double> signal(std::min<uint64_t>(wav.rate, wav.samples - first));
            for (double& x : signal)
                x = sample(in);
            auto view = compare(current, signal, wav.rate, time->value());
            canvas->setPixmap(QPixmap::fromImage(view.scaledToWidth(1120, Qt::SmoothTransformation)));
        } catch (const std::exception& e) {
            canvas->setText(e.what());
        }
    };
    QObject::connect(&timer, &QTimer::timeout, &window, update);
    for (auto field : {time, gap, gain, film, speed})
        QObject::connect(field, &QDoubleSpinBox::valueChanged, &window, [&] { timer.start(100); });
    update();
    window.show();
    QApplication::exec();
}
