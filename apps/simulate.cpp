#include "analysis.hpp"
#include "simulation/comparison.hpp"
#include "wav_io.hpp"
#include <QApplication>
#include <QCommandLineParser>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>

namespace fs = std::filesystem;
using namespace acoustic;

double bounded(double value, double low, double high, QString parameter) {
    if (!std::isfinite(value) || value < low || value > high)
        throw std::runtime_error(("Paramètre absent ou hors limites : " + parameter).toStdString());
    return value;
}

Scenario parse(const QJsonObject& json) {
    auto medium = [](QJsonObject m) {
        return Medium{bounded(m["rho_kg_m3"].toDouble(-1), .01, 30000, "rho_kg_m3"),
                      bounded(m["c_m_s"].toDouble(-1), 100, 15000, "c_m_s")};
    };
    Scenario result;
    result.site = json["site"].toString();
    result.wall.water = medium(json["eau"].toObject());
    result.wall.air = medium(json["air"].toObject());
    result.wall.gap = bounded(json["distance_air_mm"].toDouble(-1), 0, 100, "distance_air_mm") / 1000;
    result.gain = bounded(json["gain_export_db"].toDouble(-999), -60, 120, "gain_export_db");
    double total = 0;
    for (auto item : json["couches"].toArray()) {
        auto layer = item.toObject();
        double mm = bounded(layer["mm"].toDouble(-1), .01, 500, "mm");
        result.wall.layers.push_back({medium(layer), mm / 1000});
        total += mm;
    }
    if (result.wall.layers.size() != 3 || std::abs(total - json["total_mm"].toDouble(-1)) > 1e-6)
        throw std::runtime_error("Trois couches requises, de somme égale à total_mm");
    return result;
}

std::ofstream create(const fs::path& path) {
    std::ofstream out;
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.open(path, std::ios::binary);
    out << std::setprecision(15);
    return out;
}

void simulate(const fs::path& file, const fs::path& dir, QJsonObject config, double start, double duration) {
    const auto setup = parse(config);
    std::ifstream in(file, std::ios::binary);
    const auto wav = read_header(in);
    if (wav.rate > 1000000)
        throw std::runtime_error("Fréquence supérieure à 1 MHz");
    const uint64_t first = std::llround(start * wav.rate);
    if (first >= wav.samples)
        throw std::runtime_error("Début hors du fichier");
    uint64_t count = wav.samples - first;
    if (duration > 0)
        count = std::min<uint64_t>(count, std::llround(duration * wav.rate));
    if (!count || count > (UINT32_MAX - 36u) / 2)
        throw std::runtime_error("Durée WAV invalide");
    if (fs::file_size(file) < uint64_t(wav.data_at) + wav.samples * 2)
        throw std::runtime_error("Données WAV tronquées");
    in.seekg(wav.data_at + std::streamoff(first * 2));
    Filter filter(setup.wall, wav.rate);
    if (!fs::create_directory(dir))
        throw std::runtime_error("Dossier existant : " + dir.string());
    std::cout << "Simulation : " << dir << std::endl;
    auto before = create(dir / "eau.wav");
    auto after = create(dir / "air.wav");
    header(before, wav.rate, count * 2);
    header(after, wav.rate, count * 2);
    const double gain = std::pow(10., setup.gain / 20);
    double input_power = 0, output_power = 0;
    uint64_t clipped = 0, inputClipped = 0;
    std::vector<double> excerpt;
    filter.process(
        count,
        [&] {
            const double x = sample(in);
            input_power += x * x;
            if (std::abs(x) >= 32767. / 32768)
                ++inputClipped;
            if (excerpt.size() < wav.rate)
                excerpt.push_back(x);
            put16(before, static_cast<int16_t>(x * 32768));
            return x;
        },
        [&](double y) {
            output_power += y * y;
            const double v = std::round(y * gain * 32768);
            if (v > 32767 || v < -32768)
                ++clipped;
            put16(after, static_cast<int16_t>(std::clamp(v, -32768., 32767.)));
        });
    before.close();
    after.close();
    auto response = create(dir / "transfert.csv");
    response << "frequence_hz,pression_db,phase_rad,reel,imaginaire\n";
    for (size_t j = 0; j <= Filter::length / 2; ++j) {
        const double f = double(j) * wav.rate / Filter::length;
        auto h = setup.wall.pressure(f);
        response << f << ',' << 20 * log10(std::abs(h)) << ',' << std::arg(h) << ',' << h.real() << ','
                 << h.imag() << '\n';
    }
    response.close();
    auto impulse = create(dir / "impulsion.csv");
    impulse << "temps_s,coefficient\n";
    for (size_t j = 0; j < Filter::length; ++j)
        impulse << (double(j) - Filter::origin) / wav.rate << ',' << filter.impulse[j] << '\n';
    impulse.close();
    config["source"] = QString::fromStdString(fs::absolute(file).string());
    config["debut_s"] = double(first) / wav.rate;
    config["duree_s"] = double(count) / wav.rate;
    config["frequence_hz"] = int(wav.rate);
    config["saturations_export"] = qint64(clipped);
    config["saturations_entree"] = qint64(inputClipped);
    if (inputClipped)
        std::cerr << "Pleine échelle en entrée : " << inputClipped << " échantillons\n";
    config["rapport_rms_db_hors_gain"] = QJsonValue::Null;
    if (input_power > 0 && output_power > 0) {
        const double ratio = 10 * log10(output_power / input_power);
        config["rapport_rms_db_hors_gain"] = ratio;
        std::cout << "Rapport RMS hors gain : " << ratio << " dB\n";
    }
    if (clipped)
        std::cerr << "Saturation à l'export : " << clipped << " échantillons, réduire --gain-db\n";

    if (!compare(setup, excerpt, wav.rate, double(first) / wav.rate)
             .save(QString::fromStdString((dir / "comparaison.png").string())))
        throw std::runtime_error("Échec du rendu de comparaison");
    ClickOptions clicks;
    clicks.enabled = true;
    clicks.low_hz = std::min(clicks.low_hz, .2 * wav.rate);
    for (auto side : {"eau", "air"})
        analyze_wav(dir / (std::string(side) + ".wav"), dir / side, {}, clicks);
    auto parameters = create(dir / "parametres.json");
    parameters << QJsonDocument(config).toJson().toStdString();
    parameters.close();
}

int main(int argc, char** argv) {
    bool gui = false;
    for (int i = 1; i < argc; ++i)
        if (std::string(argv[i]) == "--view")
            gui = true;
    if (!gui)
        qputenv("QT_QPA_PLATFORM", "offscreen");
    else if (qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") &&
             qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        std::cerr << "Écran indisponible. Retirer --view pour exporter les fichiers.\n";
        return 2;
    }
    QApplication app(argc, argv);
    QCommandLineParser cli;
    cli.addHelpOption();
    cli.addOptions({{"input", "Fichier WAV mono PCM16 ou dossier avec --batch", "entrée"},
                    {"tank", "Fichier JSON ou planete_sauvage", "configuration", "planete_sauvage"},
                    {"sensor", "Micro aérien idéal (hydromoth)", "capteur", "hydromoth"},
                    {"start", "Début de l'extrait en secondes", "s", "0"},
                    {"duration", "Durée en secondes, 0 jusqu'à la fin", "s", "0"},
                    {"gain-db", "Gain du WAV exporté", "dB"},
                    {"gap-mm", "Distance en air libre", "mm"},
                    {"out", "Répertoire parent des simulations", "dossier", "captures/simulations"},
                    {"view", "Aperçu interactif sur une seconde"},
                    {"batch", "Traiter tous les WAV du dossier"}});
    cli.process(app);
    try {
        if (!cli.isSet("input"))
            cli.showHelp(2);
        if (cli.value("sensor") != "hydromoth")
            throw std::runtime_error("Seul le micro aérien idéal est disponible en V1");
        auto number = [&](QString key, double lo, double hi) {
            bool ok;
            const double n = cli.value(key).toDouble(&ok);
            if (!ok)
                throw std::runtime_error("Nombre attendu pour " + key.toStdString());
            return bounded(n, lo, hi, key);
        };
        const double start = number("start", 0, 1e6), duration = number("duration", 0, 1e6);
        QFile json(cli.value("tank") == "planete_sauvage" ? QString(DEFAULT_TANK) : cli.value("tank"));
        if (!json.open(QFile::ReadOnly))
            throw std::runtime_error("Configuration introuvable");
        auto config = QJsonDocument::fromJson(json.readAll()).object();
        if (cli.isSet("gain-db"))
            config["gain_export_db"] = number("gain-db", -60, 120);
        if (cli.isSet("gap-mm"))
            config["distance_air_mm"] = number("gap-mm", 0, 100);
        auto setup = parse(config);
        const fs::path input = cli.value("input").toStdString();
        if (cli.isSet("view")) {
            if (cli.isSet("batch") || !fs::is_regular_file(input))
                throw std::runtime_error("L'aperçu demande un fichier WAV unique");
            preview(setup, input, start);
            return 0;
        }
        std::vector<fs::path> files;
        if (cli.isSet("batch")) {
            for (const auto& entry : fs::directory_iterator(input))
                if (entry.is_regular_file() &&
                    QString::fromStdString(entry.path().extension().string()).toLower() == ".wav")
                    files.push_back(entry.path());
            std::sort(files.begin(), files.end());
        } else if (fs::is_regular_file(input))
            files.push_back(input);
        if (files.empty())
            throw std::runtime_error("Aucun fichier WAV à traiter");
        const fs::path root = cli.value("out").toStdString();
        fs::create_directories(root);
        auto stamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss-zzz").toStdString();
        bool failed = false;
        for (auto& file : files) {
            try {
                auto name = stamp + "_" + file.stem().string() + "_hydromoth";
                auto dir = root / name;
                for (int i = 2; fs::exists(dir); ++i)
                    dir = root / (name + "_" + std::to_string(i));
                simulate(file, dir, config, start, duration);
            } catch (const std::exception& e) {
                std::cerr << file << " : " << e.what() << '\n';
                failed = true;
            }
        }
        return failed ? 1 : 0;
    } catch (const std::exception& e) {
        std::cerr << "Erreur : " << e.what() << '\n';
        return 2;
    }
}
