#pragma once

#include "storage.hpp"

struct SeriesComparison {
    SeriesCard first, second;
    med::Comparison result;
};

QString comparisonIssue(const SeriesCard& first, const SeriesCard& second, med::Kind kind);
void writeComparisonCsv(const QString& path, const SeriesComparison& comparison);
