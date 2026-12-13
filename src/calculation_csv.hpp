#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <vector>

struct SeriesCsvRow {
    int line;
    QStringList fields;
};

std::vector<SeriesCsvRow> readSeriesCsv(const QString& contents);

struct CalculationCsv {
    QJsonObject metadata;
    QJsonArray points;
};

CalculationCsv readCalculationCsv(const QString& contents);
void writeCalculationCsv(const QString& path, const CalculationCsv& calculation);
