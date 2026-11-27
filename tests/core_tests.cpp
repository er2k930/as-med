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
        std::cout << "All core tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
