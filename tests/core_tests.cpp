#include "core.hpp"
#include <cmath>
#include <functional>
#include <iostream>
#include <stdexcept>
using namespace med;

void check(bool c, const char* m) {
    if (!c) throw std::runtime_error(m);
}

void near(double x, double y) {
    check(std::abs(x - y) <= 1e-12 + 1e-9 * std::abs(y), "numeric mismatch");
}

void expectThrow(const std::function<void()>& f, const char* m) {
    try {
        f();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error(m);
}

int main() {
    try {
        // Интерполяция
        near(interpolate({{100, .2}, {300, .6}}, 200, Kind::Frequency), .4);
        near(interpolate({{-300, .2}, {-100, .6}}, -200, Kind::BiasField), .4);
        near(interpolate({{100, .2}, {200, .4}, {300, .6}}, 100, Kind::Frequency), .2);
        near(interpolate({{100, .2}, {200, .4}, {300, .6}}, 200, Kind::Frequency), .4);
        near(interpolate({{100, .2}, {200, .4}, {300, .6}}, 300, Kind::Frequency), .6);

        // Единицы
        near(std::abs(alphaToSi(.46, "V/(cm*Oe)")) * .0005 * fieldToSi(.1, "Oe"), .0023);
        near(std::abs(alphaToSi(-.46, "V/(cm*Oe)")) * .0005 * fieldToSi(.1, "Oe"), .0023);
        near(alphaToSi(1.0, "V/A"), 1.0);
        near(xToSi(1.0, Kind::Frequency, "Hz"), 1.0);
        near(xToSi(1.0, Kind::Frequency, "kHz"), 1000.0);
        near(xToSi(1.0, Kind::Frequency, "MHz"), 1e6);
        expectThrow([] { xToSi(1.0, Kind::Frequency, "GHz"); }, "reject unknown frequency unit");
        expectThrow([] { xToSi(1.0, Kind::BiasField, "T"); }, "reject unknown field unit");
        expectThrow([] { alphaToSi(1.0, "V/(m*T)"); }, "reject unknown alpha unit");

        // Q
        std::string reason;
        near(*qualityFactor({{90, 7}, {100, 10}, {110, 7}}, reason), 5);

        // Метрики
        auto m = metrics({{0, 0}, {0, 2}});
        near(m.rmse, std::sqrt(2.));
        near(m.maxAbsoluteError, 2);

        // Сетка
        auto r = calculate({{100, .2}, {300, .6}}, Kind::Frequency, {100, 300, 10000});
        check(r.points.size() == 10000, "10000 points");
        near(r.points.front().alpha, .2);
        near(r.points.back().alpha, .6);

        // Отказы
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

        expectThrow([] { interpolate({}, 100.0, Kind::Frequency); }, "reject empty series");
        expectThrow([] { interpolate({{100, .2}}, 100.0, Kind::Frequency); }, "reject single point");
        expectThrow([] { interpolate({{300, .6}, {100, .2}}, 200.0, Kind::Frequency); }, "reject unsorted");
        expectThrow([] { interpolate({{100, .2}, {100, .4}}, 100.0, Kind::Frequency); }, "reject duplicate x");
        expectThrow([] { interpolate({{100, std::nan("")}, {200, .2}}, 150.0, Kind::Frequency); }, "reject NaN alpha");
        expectThrow([] { interpolate({{-1, .2}, {1, .6}}, 0.0, Kind::Frequency); }, "reject negative freq");
        expectThrow([] { interpolate({{1, .2}, {2.5, .6}}, 2.0, Kind::LayerCount); }, "reject non-integer N");
        expectThrow([] { calculate({{1, 1}, {10, 10}}, Kind::BiasField, {1, 10, 1}); },
                    "reject count<2 without single");
        expectThrow([] { calculate({{1, 1}, {10, 10}}, Kind::BiasField, {10, 1, 10}); }, "reject from>=to");

        // Лог сетка
        auto log = calculate({{3, 1}, {300, 2}}, Kind::Frequency, {3, 300, 3, true});
        near(log.points[0].x, 3);
        near(log.points[1].x, 30);
        near(log.points[2].x, 300);
        auto oneLogPoint = calculate({{3, 1}, {300, 2}}, Kind::Frequency, {3, 0, 1, true, true});
        near(oneLogPoint.points.front().x, 3);

        // Поиск максимума
        {
            auto res = calculate({{1, 1}, {2, 5}, {3, 2}}, Kind::BiasField, {1, 3, 3});
            check(res.hasMaximum, "maximum flag set");
            near(res.maximum.x, 2.0);
            near(res.maximum.alpha, 5.0);
        }
        {
            // Максимум на левой границе
            auto res = calculate({{1, 5}, {2, 3}, {3, 1}}, Kind::BiasField, {1, 2.5, 4});
            near(res.maximum.x, 1.0);
            near(res.maximum.alpha, 5.0);
        }
        {
            // При равенстве меньший x
            auto res = calculate({{1, 2}, {2, 2}, {3, 1}}, Kind::BiasField, {1, 3, 3});
            near(res.maximum.x, 1.0);
        }

        // U=|alpha*E|*t*H
        {
            Request rq{};
            rq.from = 1.0;
            rq.to = 3.0;
            rq.count = 3;
            rq.voltage = true;
            rq.thicknessM = 0.5;
            rq.acFieldAm = 2.0;
            auto res = calculate({{1, 2}, {2, 4}, {3, -1}}, Kind::BiasField, rq);
            check(res.voltage.size() == 3, "voltage size");
            near(res.voltage[0], 2.0); // | 2|*0.5*2
            near(res.voltage[1], 4.0); // | 4|*0.5*2
            near(res.voltage[2], 1.0); // |-1|*0.5*2
        }
        expectThrow(
            [] {
                Request rq{};
                rq.from = 1.0;
                rq.to = 2.0;
                rq.count = 2;
                rq.voltage = true;
                rq.thicknessM = 0.5;
                rq.acFieldAm = 1.0;
                calculate({{1, 1}, {2, 2}}, Kind::LayerCount, rq);
            },
            "reject voltage for LayerCount");
        expectThrow(
            [] {
                Request rq{};
                rq.from = 1.0;
                rq.to = 2.0;
                rq.count = 2;
                rq.voltage = true;
                rq.thicknessM = 0.0;
                rq.acFieldAm = 1.0;
                calculate({{1, 1}, {2, 2}}, Kind::BiasField, rq);
            },
            "reject voltage without positive thickness");

        {
            std::string why;
            check(!qualityFactor({{100, 1}, {200, 2}}, why).has_value(), "Q: <3 points");
            why.clear();
            check(!qualityFactor({{1, 10}, {2, 5}, {3, 2}}, why).has_value(), "Q: peak at boundary");
            why.clear();
            check(!qualityFactor({{1, 1}, {2, 10}, {3, 1}, {4, 10}, {5, 1}}, why).has_value(), "Q: ambiguous peak");
        }

        expectThrow([] { metrics({}); }, "reject empty metrics");
        expectThrow([] { metrics({{1.0, std::nan("")}}); }, "reject NaN in metrics");

        // Сравнение серий
        const auto aligned =
            compare({{100, .1}, {200, .2}, {300, .3}}, {{150, .19}, {250, .3}, {350, .4}}, Kind::Frequency);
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