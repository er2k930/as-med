#pragma once

#include "core.hpp"
#include <QWidget>

class Plot : public QWidget {
    std::vector<med::Point> first, second;
    QString firstLabel, secondLabel;
    QString axis = "Частота, Гц";
    bool logarithmic = false;
    bool comparison = false;
    bool discrete = false;

public:
    explicit Plot(QWidget* parent = nullptr);
    void showData(std::vector<med::Point> source,
                  std::vector<med::Point> calculated,
                  const QString& xAxis,
                  bool logScale,
                  bool discreteAxis = false);
    void showComparison(std::vector<med::Point> a,
                        std::vector<med::Point> b,
                        const QString& aLabel,
                        const QString& bLabel,
                        const QString& xAxis,
                        bool discreteAxis);

    bool hasData() const {
        return !first.empty() || !second.empty();
    }

    bool supportsLogarithmicScale() const;
    void setLogarithmicScale(bool enabled);
    void savePng(const QString& path);

protected:
    void paintEvent(QPaintEvent*) override;
};
