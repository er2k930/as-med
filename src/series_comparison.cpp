#include "series_comparison.hpp"

#include <QJsonDocument>
#include <QSaveFile>
#include <QStringConverter>
#include <QTextStream>
#include <algorithm>
#include <cmath>

QString comparisonIssue(const SeriesCard& first, const SeriesCard& second, med::Kind kind) {
    if (kind != med::Kind::LayerCount && (first.sampleId <= 0 || first.sampleId != second.sampleId))
        return "Версии образца различаются или не указаны";
    const auto a = first.conditions.simplified();
    const auto b = second.conditions.simplified();
    const auto unknownCondition = [](const QString& condition) {
        return condition.isEmpty() || condition.contains("неизвест", Qt::CaseInsensitive)
               || condition.contains("не указан", Qt::CaseInsensitive)
               || condition.contains("unknown", Qt::CaseInsensitive);
    };
    if (a != b) return "Фиксированные условия эксперимента различаются";
    if (unknownCondition(a)) return "Фиксированные условия эксперимента не подтверждены";
    const auto validSignal = [](const QString& signal) { return signal == "peak" || signal == "rms"; };
    if (!validSignal(first.signal) || !validSignal(second.signal))
        return "Тип сигнала не указан. Укажите для обеих серий peak или rms";
    if (first.signal != second.signal) return "Типы сигнала различаются: peak и rms";
    const auto equal = [](double x, double y) {
        return std::abs(x - y) <= 1e-12 + 1e-9 * std::max(std::abs(x), std::abs(y));
    };
    if (first.fieldKnown != second.fieldKnown || (first.fieldKnown && !equal(first.acFieldAm, second.acFieldAm)))
        return "Значения переменного поля Hпер различаются или указаны только для одной серии";
    if (!first.fieldKnown)
        return "Значение переменного поля Hпер не подтверждено";
    if (!equal(first.thicknessM, second.thicknessM))
        return "Толщина пьезослоя для серий различается";

    try {
        for (const auto* series : {&first, &second}) {
            med::xToSi(1, kind, series->xUnit.toStdString());
            med::alphaToSi(1, series->alphaUnit.toStdString());
        }
    } catch (const std::exception&) {
        return "Единицы одной из серий не поддерживаются";
    }
    return {};
}

void writeComparisonCsv(const QString& path, const SeriesComparison& comparison) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        throw std::runtime_error(file.errorString().toStdString());
    const auto kind = seriesKind(comparison.first.kind);
    const auto xUnit = kind == med::Kind::Frequency ? "Hz" : kind == med::Kind::BiasField ? "A/m" : "N";
    const auto describe = [](const SeriesCard& series) {
        return QJsonObject{{"revisionId", series.id}, {"title", series.title}, {"source", series.source},
                           {"sampleVersionId", series.sampleId}, {"conditions", series.conditions},
                           {"signal", series.signal}, {"origin", series.origin},
                           {"acFieldAm", series.fieldKnown ? QJsonValue(series.acFieldAm) : QJsonValue(QJsonValue::Null)},
                           {"thicknessM", series.thicknessM}};
    };
    const auto& result = comparison.result;
    QJsonObject metadata{{"kind", comparison.first.kind},
                         {"xUnit", xUnit},
                         {"alphaUnit", "V/A"},
                         {"first", describe(comparison.first)},
                         {"second", describe(comparison.second)},
                         {"count", qint64(result.points.size())},
                         {"rmse", result.errors.rmse},
                         {"maxAbsoluteError", result.errors.maxAbsoluteError}};
    auto json = QString::fromUtf8(QJsonDocument(metadata).toJson(QJsonDocument::Compact));
    json.replace('"', "\"\"");
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << "AS_MED;1;comparison\nmetadata;\"" << json << "\"\n"
        << "x_si;alpha_first_si;alpha_second_si;absolute_error_si\n";
    for (const auto& point : result.points) {
        out << QString::number(point.x, 'g', 17) << ';' << QString::number(point.first, 'g', 17) << ';'
            << QString::number(point.second, 'g', 17) << ';'
            << QString::number(std::abs(point.first - point.second), 'g', 17) << '\n';
    }
    out.flush();
    if (out.status() != QTextStream::Ok || !file.commit())
        throw std::runtime_error(QString("Не удалось записать CSV: %1").arg(file.errorString()).toStdString());
}
