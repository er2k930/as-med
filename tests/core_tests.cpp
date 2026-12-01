#include "core.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace med;

void check(bool c, const char* m) {
    if (!c) throw std::runtime_error(m);
}

void near(double x, double y) {
    check(std::abs(x - y) <= 1e-12 + 1e-9 * std::abs(y), "numeric mismatch");
}

int main() {
    try {
        near(interpolate({{100, .2}, {300, .6}}, 200, Kind::Frequency), .4);
        near(interpolate({{-300, .2}, {-100, .6}}, -200, Kind::BiasField), .4);
        near(std::abs(alphaToSi(.46, "V/(cm*Oe)")) * .0005 * fieldToSi(.1, "Oe"), .0023);
        near(std::abs(alphaToSi(-.46, "V/(cm*Oe)")) * .0005 * fieldToSi(.1, "Oe"), .0023);
        std::string reason;
        near(*qualityFactor({{90, 7}, {100, 10}, {110, 7}}, reason), 5);
        auto m = metrics({{0, 0}, {0, 2}});
        near(m.rmse, std::sqrt(2.));
        near(m.maxAbsoluteError, 2);
        auto r = calculate({{100, .2}, {300, .6}}, Kind::Frequency, {100, 300, 10000});
        check(r.points.size() == 10000, "10000 points");
        near(r.points.front().alpha, .2);
        near(r.points.back().alpha, .6);
        bool threw = false;
        try {
            interpolate({{1, 2}, {3, 4}}, 4, Kind::Frequency);
        } catch (...) {
            threw = true;
        }
        check(threw, "reject extrapolation");
        threw = false;
        try {
            interpolate({{1, 2}, {3, 4}}, 2, Kind::LayerCount);
        } catch (...) {
            threw = true;
        }
        check(threw, "reject missing N");
        threw = false;
        try {
            calculate({{100, .2}, {300, .6}}, Kind::Frequency, {0, 300, 10, true});
        } catch (...) {
            threw = true;
        }
        check(threw, "reject log nonpositive");

        auto log = calculate({{3, 1}, {300, 2}}, Kind::Frequency, {3, 300, 3, true});
        near(log.points[0].x, 3);
        near(log.points[1].x, 30);
        near(log.points[2].x, 300);
        auto oneLogPoint = calculate({{3, 1}, {300, 2}}, Kind::Frequency, {3, 0, 1, true, true});
        near(oneLogPoint.points.front().x, 3);

        const auto aligned = compare({{100, .1}, {200, .2}, {300, .3}},
                                     {{150, .19}, {250, .3}, {350, .4}}, Kind::Frequency);
        check(aligned.points.size() == 4, "common range and combined frequency arguments");
        near(aligned.points.front().x, 150);
        near(aligned.points[1].second, .245);
        near(aligned.points.back().x, 300);
        near(aligned.errors.rmse, std::sqrt((.04 * .04 + .045 * .045 + 2 * .05 * .05) / 4));
        near(aligned.errors.maxAbsoluteError, .05);

        const auto bias = compare({{-300, .2}, {-100, .6}}, {{-200, .4}, {0, .8}}, Kind::BiasField);
        check(bias.points.size() == 2, "common field arguments include negatives");
        near(bias.errors.rmse, 0);

        const auto layers = compare({{1, .1, 1}, {3, .3, 2}}, {{2, .25, 1}, {3, .35, 2}}, Kind::LayerCount);
        check(layers.points.size() == 1 && layers.points.front().x == 3, "layer counts require exact shared N");
        near(layers.errors.rmse, .05);
        threw = false;
        try {
            compare({{1, .1, 1}}, {{1, .1, 2}}, Kind::LayerCount);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        check(threw, "reject different sample versions at the same N");
        threw = false;
        try {
            compare({{1, .1}, {2, .2}}, {{3, .3}, {4, .4}}, Kind::Frequency);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        check(threw, "reject disjoint ranges");

        std::cout << "All core tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
