#include "calculation_csv.hpp"

#include <QJsonDocument>
#include <QSaveFile>
#include <QStringList>
#include <QTextStream>
#include <cmath>
#include <stdexcept>

namespace {

const QString signature = "AS_MED;1;calculation";
const QStringList columns{"x_si", "alpha_si", "voltage_v"};

[[noreturn]] void invalid(int line, const QString& field, const QString& reason) {
    throw std::runtime_error(QString("CSV, строка %1, поле %2: %3").arg(line).arg(field, reason).toStdString());
}

class CsvReader {
    const QString& text;
    QChar separator;
    qsizetype position = 0;
    int line = 1;

public:
    explicit CsvReader(const QString& contents, QChar delimiter = ';') : text(contents), separator(delimiter) {
        if (text.startsWith(QChar::ByteOrderMark)) ++position;
    }

    bool atEnd() const { return position == text.size(); }
    int lineNumber() const { return line; }
    void skipComments() {
        while (!atEnd()) {
            auto start = position;
            while (start < text.size() && (text[start] == ' ' || text[start] == '\t')) ++start;
            if (start == text.size() || text[start] != '#') return;
            while (!atEnd() && text[position] != '\n' && text[position] != '\r') ++position;
            if (!atEnd() && text[position++] == '\r' && !atEnd() && text[position] == '\n') ++position;
            ++line;
        }
    }

    QStringList next() {
        const int start = line;
        QStringList fields;
        QString field;
        bool quoted = false;
        bool closedQuote = false;
        while (!atEnd()) {
            const auto ch = text[position++];
            if (quoted) {
                if (ch == '"' && !atEnd() && text[position] == '"') {
                    field += '"';
                    ++position;
                } else if (ch == '"') {
                    quoted = false;
                    closedQuote = true;
                } else {
                    field += ch;
                    if (ch == '\n' || (ch == '\r' && (atEnd() || text[position] != '\n'))) ++line;
                }
                continue;
            }
            if (ch == '\r' || ch == '\n') {
                if (ch == '\r' && !atEnd() && text[position] == '\n') ++position;
                ++line;
                fields << field;
                return fields;
            }
            if (ch == separator) {
                fields << field;
                field.clear();
                closedQuote = false;
            } else if (closedQuote) {
                invalid(start, QString::number(fields.size() + 1), "после закрывающей кавычки ожидается разделитель");
            } else if (ch == '"') {
                if (!field.isEmpty()) invalid(start, QString::number(fields.size() + 1), "неожиданная кавычка");
                quoted = true;
            } else {
                field += ch;
            }
        }
        if (quoted) invalid(start, QString::number(fields.size() + 1), "незакрытая кавычка");
        fields << field;
        return fields;
    }
};

double number(const QString& text, int line, const QString& field) {
    bool ok = false;
    const double value = text.toDouble(&ok);
    if (!ok || !std::isfinite(value)) invalid(line, field, "ожидается конечное число");
    return value;
}

} // namespace

std::vector<SeriesCsvRow> readSeriesCsv(const QString& contents) {
    QChar delimiter = ';';
    for (auto line : contents.split('\n')) {
        line = line.trimmed();
        if (line.startsWith(QChar::ByteOrderMark)) line.remove(0, 1);
        if (line.isEmpty() || line.startsWith('#')) continue;
        bool quoted = false;
        bool found = false;
        for (const auto ch : line) {
            if (ch == '"') quoted = !quoted;
            if (!quoted && (ch == ';' || ch == ',')) {
                delimiter = ch;
                found = true;
                break;
            }
        }
        if (found) break;
    }
    CsvReader reader(contents, delimiter);
    std::vector<SeriesCsvRow> rows;
    while (!reader.atEnd()) {
        reader.skipComments();
        if (reader.atEnd()) break;
        const auto line = reader.lineNumber();
        auto fields = reader.next();
        if (fields.size() == 1 && fields.front().trimmed().isEmpty()) continue;
        rows.push_back({line, std::move(fields)});
    }
    return rows;
}

CalculationCsv readCalculationCsv(const QString& contents) {
    CsvReader reader(contents);
    if (reader.next() != signature.split(';'))
        invalid(1, "формат", "ожидается AS_MED;1;calculation");
    const auto metadataLine = reader.lineNumber();
    const auto fields = reader.next();
    if (fields.size() != 2 || fields.front() != "metadata")
        invalid(metadataLine, "metadata", "ожидается одно поле JSON");
    const auto document = QJsonDocument::fromJson(fields[1].toUtf8());
    if (!document.isObject()) invalid(metadataLine, "metadata", "ожидается объект JSON");
    auto metadata = document.object();
    const auto snapshot = metadata.value("snapshot").toObject();
    const auto kind = snapshot.value("kind").toString();
    if (kind != "FREQUENCY" && kind != "BIAS_FIELD" && kind != "LAYER_COUNT")
        invalid(metadataLine, "kind", "неизвестный тип зависимости");
    const auto headerLine = reader.lineNumber();
    if (reader.next() != columns)
        invalid(headerLine, "заголовок", "ожидается x_si;alpha_si;voltage_v");

    QJsonArray points;
    while (!reader.atEnd()) {
        const auto line = reader.lineNumber();
        const auto row = reader.next();
        if (row.size() == 1 && row.first().isEmpty()) continue;
        if (row.size() != columns.size()) invalid(line, "точка", "ожидается три столбца");
        const double x = number(row[0], line, columns[0]);
        const double alpha = number(row[1], line, columns[1]);
        const QJsonValue voltage = row[2].isEmpty() ? QJsonValue(QJsonValue::Null)
                                                   : QJsonValue(number(row[2], line, columns[2]));
        points.append(QJsonArray{x, alpha, voltage});
    }
    if (points.isEmpty()) invalid(reader.lineNumber(), "точки", "в файле нет результатов");
    metadata["origin"] = "calculated";
    return {std::move(metadata), std::move(points)};
}

void writeCalculationCsv(const QString& path, const CalculationCsv& calculation) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        throw std::runtime_error(file.errorString().toStdString());

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    QString metadata = QString::fromUtf8(QJsonDocument(calculation.metadata).toJson(QJsonDocument::Compact));
    metadata.replace('"', "\"\"");
    out << signature << '\n' << "metadata;\"" << metadata << "\"\n" << columns.join(';') << '\n';
    for (const auto value : calculation.points) {
        const auto point = value.toArray();
        out << QString::number(point[0].toDouble(), 'g', 17) << ';'
            << QString::number(point[1].toDouble(), 'g', 17) << ';'
            << (point.at(2).isDouble() ? QString::number(point.at(2).toDouble(), 'g', 17) : QString()) << '\n';
    }
    out.flush();
    if (out.status() != QTextStream::Ok || !file.commit())
        throw std::runtime_error(QString("Не удалось записать CSV: %1").arg(file.errorString()).toStdString());
}
