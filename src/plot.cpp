#include "plot.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

Plot::Plot(QWidget* parent)
    : QWidget(parent) {
    setMinimumHeight(300);
    setAutoFillBackground(true);
}

void Plot::showData(std::vector<med::Point> source,
                    std::vector<med::Point> calculated,
                    const QString& xAxis,
                    bool logScale,
                    bool discreteAxis) {
    if (logScale && !discreteAxis) {
        // A positive calculation interval may come from a series that also has nonpositive arguments.
        source.erase(std::remove_if(source.begin(), source.end(), [](const med::Point& point) { return point.x <= 0; }),
                     source.end());
    }
    first = std::move(source);
    second = std::move(calculated);
    firstLabel = "Исходные точки";
    secondLabel = "Расчётная кривая";
    axis = xAxis;
    discrete = discreteAxis;
    comparison = false;
    setLogarithmicScale(logScale);
}

void Plot::showComparison(std::vector<med::Point> a,
                          std::vector<med::Point> b,
                          const QString& aLabel,
                          const QString& bLabel,
                          const QString& xAxis,
                          bool discreteAxis) {
    first = std::move(a);
    second = std::move(b);
    firstLabel = aLabel;
    secondLabel = bLabel;
    axis = xAxis;
    discrete = discreteAxis;
    comparison = true;
    setLogarithmicScale(logarithmic);
}

bool Plot::supportsLogarithmicScale() const {
    const auto positive = [](const med::Point& point) { return point.x > 0; };
    return !discrete && (!first.empty() || !second.empty()) && std::all_of(first.begin(), first.end(), positive)
           && std::all_of(second.begin(), second.end(), positive);
}

void Plot::setLogarithmicScale(bool enabled) {
    logarithmic = enabled && supportsLogarithmicScale();
    update();
}

void Plot::savePng(const QString& path) {
    QPixmap pixmap(size() * devicePixelRatioF());
    pixmap.setDevicePixelRatio(devicePixelRatioF());
    pixmap.fill(Qt::white);
    render(&pixmap);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !pixmap.save(&file, "PNG") || !file.commit())
        throw std::runtime_error("Не удалось сохранить график в PNG");
}

void Plot::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = rect().adjusted(82, 46, -28, -63);
    const auto xLabel = logarithmic ? axis + " (лог. шкала)" : axis;
    painter.setPen(QColor("#202939"));
    painter.drawText(QRectF(box.left(), height() - 32, box.width(), 25), Qt::AlignCenter, xLabel);
    painter.save();
    painter.translate(16, box.center().y());
    painter.rotate(-90);
    painter.drawText(QRectF(-box.height() / 2, -12, box.height(), 24), Qt::AlignCenter, "αE, В/А");
    painter.restore();
    if (first.empty() && second.empty()) {
        painter.drawText(box,
                         Qt::AlignCenter,
                         comparison ? "Выберите две серии и нажмите «Сравнить»"
                                    : "Импортируйте серию и запустите расчёт");
        return;
    }

    const auto& initial = first.empty() ? second.front() : first.front();
    double xmin = initial.x, xmax = initial.x, ymin = initial.alpha, ymax = initial.alpha;
    for (const auto* curve : {&first, &second}) {
        for (const auto& point : *curve) {
            xmin = std::min(xmin, point.x);
            xmax = std::max(xmax, point.x);
            ymin = std::min(ymin, point.alpha);
            ymax = std::max(ymax, point.alpha);
        }
    }
    const auto xCoordinate = [this](double x) { return logarithmic ? std::log(x) : x; };
    double left = xCoordinate(xmin), right = xCoordinate(xmax);
    if (left == right) {
        const auto padding = logarithmic ? .5 : std::max(.5, std::abs(left) * .05);
        left -= padding;
        right += padding;
    }
    const auto yPadding = ymin == ymax ? std::max(.01, std::abs(ymin) * .05) : (ymax - ymin) * .06;
    ymin -= yPadding;
    ymax += yPadding;
    const auto mapX = [&](double x) { return box.left() + box.width() * (xCoordinate(x) - left) / (right - left); };
    const auto mapY = [&](double y) { return box.bottom() - box.height() * (y - ymin) / (ymax - ymin); };
    const auto drawXTick = [&](double x) {
        const auto px = mapX(x);
        painter.setPen(QColor("#e5e7eb"));
        painter.drawLine(QPointF(px, box.top()), QPointF(px, box.bottom()));
        painter.setPen(QColor("#475569"));
        painter.drawText(QRectF(px - 37, box.bottom() + 6, 74, 22), Qt::AlignCenter, QString::number(x, 'g', 5));
    };
    for (int i = 0; i <= 4; ++i) {
        const double t = i / 4.;
        const double y = ymin + (ymax - ymin) * t;
        const auto py = mapY(y);
        painter.setPen(QColor("#e5e7eb"));
        painter.drawLine(QPointF(box.left(), py), QPointF(box.right(), py));
        painter.setPen(QColor("#475569"));
        painter.drawText(QRectF(box.left() - 62, py - 10, 55, 20),
                         Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(y, 'g', 4));
    }
    if (discrete) {
        const int intervals = int(std::min(4., xmax - xmin));
        for (int i = 0; i <= intervals; ++i)
            drawXTick(intervals == 0 ? xmin : std::round(xmin + (xmax - xmin) * i / intervals));
    } else {
        for (int i = 0; i <= 4; ++i) {
            const double coordinate = left + (right - left) * i / 4.;
            drawXTick(logarithmic ? std::exp(coordinate) : coordinate);
        }
    }
    painter.setPen(QColor("#64748b"));
    painter.drawRect(box);

    const QColor firstColor = comparison ? QColor("#1761a6") : QColor("#b4234b");
    const QColor secondColor = comparison ? QColor("#bc560b") : QColor("#1761a6");
    const auto drawCurve = [&](const std::vector<med::Point>& curve, const QColor& color, bool line, bool square) {
        if (curve.empty()) return;
        if (line && curve.size() > 1) {
            QPainterPath path;
            path.moveTo(mapX(curve.front().x), mapY(curve.front().alpha));
            for (size_t i = 1; i < curve.size(); ++i) path.lineTo(mapX(curve[i].x), mapY(curve[i].alpha));
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(color, 2, square ? Qt::DashLine : Qt::SolidLine));
            painter.drawPath(path);
        }
        if (!line || curve.size() <= (comparison ? 100u : 1u)) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            for (const auto& point : curve) {
                const QPointF center(mapX(point.x), mapY(point.alpha));
                if (square)
                    painter.drawRect(QRectF(center - QPointF(3, 3), QSizeF(6, 6)));
                else
                    painter.drawEllipse(center, 3.5, 3.5);
            }
        }
    };
    drawCurve(first, firstColor, comparison, false);
    drawCurve(second, secondColor, true, comparison);

    const auto drawLegend = [&](const QColor& color, const QString& text, double x, double width, bool dashed) {
        painter.setPen(QPen(color, 2, dashed ? Qt::DashLine : Qt::SolidLine));
        painter.drawLine(QPointF(x, 21), QPointF(x + 22, 21));
        painter.setPen(QColor("#202939"));
        const auto label = painter.fontMetrics().elidedText(text, Qt::ElideRight, int(width - 32));
        painter.drawText(QRectF(x + 29, 11, width - 29, 20), Qt::AlignVCenter, label);
    };
    const auto width = box.width() / 2;
    if (!first.empty()) drawLegend(firstColor, firstLabel, box.left(), width, false);
    if (!second.empty())
        drawLegend(secondColor, secondLabel, box.left() + (first.empty() ? 0 : width), width, comparison);
}
