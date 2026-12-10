#pragma once
#include "transmission.hpp"
#include <QImage>
#include <QString>
#include <filesystem>

struct Scenario {
    acoustic::Wall wall;
    double gain;
    QString site;
};
QImage compare(const Scenario& setup, const std::vector<double>& input, unsigned rate, double start);
void preview(const Scenario& setup, const std::filesystem::path& input, double start);
