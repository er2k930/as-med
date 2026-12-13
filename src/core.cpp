#include "core.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace med {
constexpr double pi = 3.1415926535897932384626433832795;

static void finite(double v) {
    if (!std::isfinite(v)) throw std::runtime_error("INVALID_VALUE: NaN/Inf");
}

double fieldToSi(double v, const std::string& u) {
    finite(v);
    if (u == "A/m") return v;
    if (u == "Oe") return v * 1000 / (4 * pi);
    throw std::runtime_error("UNSUPPORTED_UNIT: H");
}

double xToSi(double v, Kind k, const std::string& u) {
    finite(v);
    if (k == Kind::LayerCount) {
        if (u != "N") throw std::runtime_error("UNSUPPORTED_UNIT: N");
        return v;
    }
    if (k == Kind::BiasField) return fieldToSi(v, u);
    if (u == "Hz") return v;
    if (u == "kHz") return v * 1000;
    if (u == "MHz") return v * 1e6;
    throw std::runtime_error("UNSUPPORTED_UNIT: frequency");
}

double alphaToSi(double v, const std::string& u) {
    finite(v);
    if (u == "V/A") return v;
    if (u == "V/(cm*Oe)") return v * 4 * pi / 10;
    throw std::runtime_error("UNSUPPORTED_UNIT: alpha");
}

static void validate(const std::vector<Point>& p, Kind kind) {
    if (p.empty()) throw std::runtime_error("INVALID_VALUE: empty series");
    for (size_t i = 0; i < p.size(); ++i) {
        finite(p[i].x);
        finite(p[i].alpha);
        if (i && p[i].x <= p[i - 1].x) throw std::runtime_error("DUPLICATE_ARGUMENT: points must be sorted and unique");
        if (kind == Kind::Frequency && p[i].x <= 0) throw std::runtime_error("INVALID_VALUE: f must be positive");
        if (kind == Kind::LayerCount && (p[i].x < 1 || std::floor(p[i].x) != p[i].x))
            throw std::runtime_error("INVALID_VALUE: N must be positive integer");
    }
    if (kind != Kind::LayerCount && p.size() < 2)
        throw std::runtime_error("INVALID_VALUE: interpolation needs 2 points");
}

static double interpolateValidated(const std::vector<Point>& p, double x, Kind k) {
    finite(x);
    if (x < p.front().x || x > p.back().x) throw std::runtime_error("OUT_OF_RANGE: outside published series");
    auto it = std::lower_bound(p.begin(), p.end(), x, [](const Point& a, double b) { return a.x < b; });
    if (it != p.end() && it->x == x) return it->alpha;
    if (k == Kind::LayerCount) throw std::runtime_error("POINT_NOT_FOUND: N is missing");
    auto left = std::prev(it);
    return left->alpha + (it->alpha - left->alpha) * (x - left->x) / (it->x - left->x);
}

double interpolate(const std::vector<Point>& points, double x, Kind kind) {
    validate(points, kind);
    return interpolateValidated(points, x, kind);
}

std::optional<double> qualityFactor(const std::vector<Point>& p, std::string& reason) {
    reason.clear();
    if (p.size() < 3) {
        reason = "Q_UNAVAILABLE: fewer than 3 points";
        return std::nullopt;
    }
    size_t peak = 0;
    for (size_t i = 1; i < p.size(); ++i)
        if (std::abs(p[i].alpha) > std::abs(p[peak].alpha)) peak = i;
    if (peak == 0 || peak + 1 == p.size()) {
        reason = "Q_UNAVAILABLE: maximum at boundary";
        return std::nullopt;
    }
    double peakValue = std::abs(p[peak].alpha), level = 0.7 * peakValue;
    for (size_t i = 0; i < p.size(); ++i)
        if (i != peak && std::abs(p[i].alpha) >= peakValue) {
            reason = "Q_UNAVAILABLE: ambiguous peak";
            return std::nullopt;
        }
    auto crossing = [&](bool left) -> std::optional<double> {
        if (left) {
            for (size_t i = peak; i > 0; --i) {
                double a = std::abs(p[i - 1].alpha), b = std::abs(p[i].alpha);
                if (a <= level && b > level) return p[i - 1].x + (level - a) * (p[i].x - p[i - 1].x) / (b - a);
            }
        } else {
            for (size_t i = peak; i + 1 < p.size(); ++i) {
                double a = std::abs(p[i].alpha), b = std::abs(p[i + 1].alpha);
                if (a > level && b <= level) return p[i].x + (level - a) * (p[i + 1].x - p[i].x) / (b - a);
            }
        }
        return std::nullopt;
    };
    auto a = crossing(true), b = crossing(false);
    if (!a || !b || *b <= *a) {
        reason = "Q_UNAVAILABLE: missing 0.7 crossings";
        return std::nullopt;
    }
    return p[peak].x / (*b - *a);
}

Result calculate(const std::vector<Point>& p,
                 Kind k,
                 const Request& r,
                 const std::atomic_bool* cancel,
                 const std::function<void(int, int)>& progress) {
    validate(p, k);
    finite(r.from);
    finite(r.to);
    if (r.voltage && (k == Kind::LayerCount || r.thicknessM <= 0 || r.acFieldAm < 0))
        throw std::runtime_error("VOLTAGE_UNAVAILABLE: invalid thickness, field or series kind");
    Result out;
    int n = r.single ? 1 : r.count;
    if (n < 1 || n > 1000000 || (!r.single && (n < 2 || r.from >= r.to))
        || (r.logarithmic && (r.from <= 0 || (!r.single && r.to <= 0))))
        throw std::runtime_error("INVALID_GRID");
    if (r.from < p.front().x || (!r.single && r.to > p.back().x) || r.from > p.back().x)
        throw std::runtime_error("OUT_OF_RANGE");
    out.points.reserve(n);
    if (r.voltage) out.voltage.reserve(n);
    for (int i = 0; i < n; ++i) {
        if (cancel && cancel->load()) throw std::runtime_error("CANCELLED");
        double t = n == 1 ? 0 : double(i) / (n - 1);
        double x = r.single ? r.from
                            : (r.logarithmic ? std::exp(std::log(r.from) + (std::log(r.to) - std::log(r.from)) * t)
                                             : r.from + (r.to - r.from) * t);
        if (i == 0) x = r.from;
        if (i == n - 1 && !r.single) x = r.to;
        double y = interpolateValidated(p, x, k);
        out.points.push_back({x, y, 0});
        if (r.voltage) out.voltage.push_back(std::abs(y) * r.thicknessM * r.acFieldAm);
        if (progress && (i % 256 == 0 || i + 1 == n)) progress(i + 1, n);
    }
    double a = r.from, b = r.single ? r.from : r.to;
    out.maximum = {a, interpolateValidated(p, a, k), 0};
    out.hasMaximum = true;
    auto upd = [&](Point v) {
        if (v.alpha > out.maximum.alpha || (v.alpha == out.maximum.alpha && v.x < out.maximum.x)) out.maximum = v;
    };
    upd({b, interpolateValidated(p, b, k), 0});
    for (auto v : p)
        if (v.x >= a && v.x <= b) upd(v);
    if (k == Kind::Frequency) out.q = qualityFactor(p, out.qDiagnostic);
    return out;
}

Metrics metrics(const std::vector<std::pair<double, double>>& pairs) {
    if (pairs.empty()) throw std::runtime_error("METRICS_UNAVAILABLE: no aligned pairs");
    long double norm = 0;
    double maximum = 0;
    for (auto [a, b] : pairs) {
        finite(a);
        finite(b);
        const double difference = std::abs(a - b);
        finite(difference);
        norm = std::hypot(norm, static_cast<long double>(difference));
        maximum = std::max(maximum, difference);
    }
    return {static_cast<double>(norm / std::sqrt(static_cast<long double>(pairs.size()))), maximum};
}

Comparison compare(const std::vector<Point>& first, const std::vector<Point>& second, Kind kind) {
    validate(first, kind);
    validate(second, kind);
    Comparison result;
    if (kind == Kind::LayerCount) {
        auto a = first.begin();
        auto b = second.begin();
        while (a != first.end() && b != second.end()) {
            if (a->x < b->x)
                ++a;
            else if (b->x < a->x)
                ++b;
            else {
                if (a->layerSampleId <= 0 || a->layerSampleId != b->layerSampleId)
                    throw std::runtime_error("При одинаковом N образцы различаются или не указаны");
                result.points.push_back({a->x, a->alpha, b->alpha});
                ++a;
                ++b;
            }
        }
    } else {
        const double low = std::max(first.front().x, second.front().x);
        const double high = std::min(first.back().x, second.back().x);
        if (low > high) throw std::runtime_error("Диапазоны аргументов не пересекаются");
        std::vector<double> arguments;
        arguments.reserve(first.size() + second.size());
        for (const auto* series : {&first, &second}) {
            for (const auto& point : *series) {
                if (point.x > high) break;
                if (point.x >= low) arguments.push_back(point.x);
            }
        }
        std::sort(arguments.begin(), arguments.end());
        arguments.erase(std::unique(arguments.begin(), arguments.end()), arguments.end());
        result.points.reserve(arguments.size());
        for (double x : arguments)
            result.points.push_back({x, interpolateValidated(first, x, kind), interpolateValidated(second, x, kind)});
    }
    if (result.points.empty()) throw std::runtime_error("Нет общих целых значений числа слоёв N");
    std::vector<std::pair<double, double>> pairs;
    pairs.reserve(result.points.size());
    for (const auto& point : result.points) pairs.emplace_back(point.first, point.second);
    result.errors = metrics(pairs);
    return result;
}
} // namespace med
