#pragma once

#include <atomic>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace med {
enum class Kind {
    Frequency,
    BiasField,
    LayerCount
};

struct Point {
    double x = 0, alpha = 0;
    int layerSampleId = 0;
};

struct Request {
    double from = 0, to = 0;
    int count = 2;
    bool logarithmic = false;
    bool single = false;
    bool voltage = false;
    double thicknessM = 0;
    double acFieldAm = 0;
};

struct Result {
    std::vector<Point> points;
    Point maximum;
    bool hasMaximum = false;
    std::optional<double> q;
    std::string qDiagnostic;
    std::vector<double> voltage;
};

double xToSi(double value, Kind kind, const std::string& unit);
double alphaToSi(double value, const std::string& unit);
double fieldToSi(double value, const std::string& unit);
double interpolate(const std::vector<Point>& points, double x, Kind kind);
Result calculate(const std::vector<Point>& points,
                 Kind kind,
                 const Request& request,
                 const std::atomic_bool* cancel = nullptr,
                 const std::function<void(int, int)>& progress = {});
std::optional<double> qualityFactor(const std::vector<Point>& points, std::string& diagnostic);

struct Metrics {
    double rmse = 0, maxAbsoluteError = 0;
};

Metrics metrics(const std::vector<std::pair<double, double>>& aligned);

struct AlignedPoint {
    double x, first, second;
};

struct Comparison {
    std::vector<AlignedPoint> points;
    Metrics errors;
};

// Frequency and field use the combined measured arguments within the common range.
// Layer count uses common integer keys and requires the same sample at each pair.
Comparison compare(const std::vector<Point>& first, const std::vector<Point>& second, Kind kind);

} // namespace med
