#pragma once

#include "core.hpp"
#include <QJsonObject>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

struct MaterialCard {
    QString name, property, unit, source;
    double value;
};

struct SampleCard {
    QString name, clamp;
    double length, width;
    QVector<QPair<int, double>> layers;
};

struct SeriesCard {
    int id = 0;
    QString title, kind, source, xUnit, alphaUnit, origin, signal, conditions, hash;
    int sampleId = 0;
    double thicknessM = 0, acFieldAm = 0;
    bool fieldKnown = false;
};

med::Kind seriesKind(const QString& kind);

struct StoredStudy {
    int id = 0;
    QString name, snapshot, result, created;
};

class Storage {
    QSqlDatabase db;
    void exec(const QString& sql);

public:
    explicit Storage(const QString& path);
    ~Storage();
    int createMaterial(const QString& name,
                       const QString& property,
                       double value,
                       const QString& unit,
                       const QString& source);
    int createSample(const QString& name,
                     double lengthM,
                     double widthM,
                     const QString& clamp,
                     const QVector<QPair<int, double>>& layers);
    MaterialCard material(int id) const;
    SampleCard sample(int versionId) const;
    QVector<QPair<int, QString>> samples() const;
    QVector<QPair<int, QString>> materials() const;
    int importSeries(const SeriesCard& series, const std::vector<med::Point>& points);
    QVector<SeriesCard> series() const;
    std::vector<med::Point> points(int seriesId) const;
    int saveStudy(const QString& name, const QJsonObject& snapshot, const QJsonObject& result, const QString& key);
    QVector<StoredStudy> studies() const;
    void backup(const QString& destination);
    void restore(const QString& source);
    QString databasePath() const;

    bool materialExists(const QString& name) const;
    bool sampleExists(const QString& name) const;
    bool seriesTitleExists(const QString& title) const;
    bool studyNameExists(const QString& name) const;
};
