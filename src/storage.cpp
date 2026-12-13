#include "storage.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <cmath>
#include <stdexcept>

static void require(bool ok, const QSqlQuery& q) {
    if (!ok) throw std::runtime_error(q.lastError().text().toStdString());
}

void Storage::exec(const QString& sql) {
    QSqlQuery q(db);
    require(q.exec(sql), q);
}

Storage::Storage(const QString& path) {
    db = QSqlDatabase::addDatabase("QSQLITE", "med_primary");
    db.setDatabaseName(path);
    if (!db.open()) throw std::runtime_error(db.lastError().text().toStdString());
    exec("PRAGMA foreign_keys=ON");
    exec("PRAGMA busy_timeout=5000");
    exec("CREATE TABLE IF NOT EXISTS schema_migrations(version INTEGER PRIMARY "
         "KEY,applied_utc TEXT NOT NULL)");
    exec("CREATE TABLE IF NOT EXISTS sources(id INTEGER PRIMARY KEY,citation "
         "TEXT NOT NULL UNIQUE)");
    exec("CREATE TABLE IF NOT EXISTS materials(id INTEGER PRIMARY KEY,name TEXT "
         "NOT NULL UNIQUE)");
    exec("CREATE TABLE IF NOT EXISTS material_properties(id INTEGER PRIMARY "
         "KEY,material_id INTEGER NOT NULL "
         "REFERENCES materials(id),property TEXT NOT NULL,value REAL NOT "
         "NULL,unit TEXT NOT NULL,source_id INTEGER "
         "REFERENCES sources(id))");
    exec("CREATE TABLE IF NOT EXISTS samples(id INTEGER PRIMARY KEY,name TEXT "
         "NOT NULL UNIQUE)");
    exec("CREATE TABLE IF NOT EXISTS sample_versions(id INTEGER PRIMARY "
         "KEY,sample_id INTEGER NOT NULL REFERENCES "
         "samples(id),version INTEGER NOT NULL,length_m REAL NOT NULL "
         "CHECK(length_m>0),width_m REAL NOT NULL "
         "CHECK(width_m>0),clamping TEXT NOT NULL,UNIQUE(sample_id,version))");
    exec("CREATE TABLE IF NOT EXISTS sample_layers(id INTEGER PRIMARY "
         "KEY,sample_version_id INTEGER NOT NULL REFERENCES "
         "sample_versions(id),position INTEGER NOT NULL,material_id INTEGER NOT "
         "NULL REFERENCES materials(id),role TEXT "
         "NOT NULL,thickness_m REAL NOT NULL "
         "CHECK(thickness_m>0),UNIQUE(sample_version_id,position))");
    exec("CREATE TABLE IF NOT EXISTS datasets(id INTEGER PRIMARY KEY,title TEXT "
         "NOT NULL)");
    exec("CREATE TABLE IF NOT EXISTS dataset_revisions(id INTEGER PRIMARY "
         "KEY,dataset_id INTEGER NOT NULL REFERENCES "
         "datasets(id),version INTEGER NOT NULL,status TEXT NOT NULL "
         "CHECK(status IN ('published','archived')),kind "
         "TEXT NOT NULL CHECK(kind IN "
         "('FREQUENCY','BIAS_FIELD','LAYER_COUNT')),source TEXT NOT NULL,origin "
         "TEXT NOT "
         "NULL,signal_type TEXT NOT NULL,x_unit TEXT NOT NULL,alpha_unit TEXT "
         "NOT NULL,sample_version_id INTEGER "
         "REFERENCES sample_versions(id),conditions TEXT NOT NULL,thickness_m "
         "REAL,ac_field_am REAL,field_known "
         "INTEGER NOT NULL DEFAULT 0,content_hash TEXT NOT "
         "NULL,UNIQUE(dataset_id,version))");
    exec("CREATE TABLE IF NOT EXISTS dataset_points(id INTEGER PRIMARY "
         "KEY,revision_id INTEGER NOT NULL REFERENCES "
         "dataset_revisions(id),row_no INTEGER NOT NULL,x_original REAL NOT "
         "NULL,alpha_original REAL NOT NULL,x_si "
         "REAL NOT NULL,alpha_si REAL NOT NULL,sample_version_id INTEGER "
         "REFERENCES "
         "sample_versions(id),UNIQUE(revision_id,x_si))");
    exec("CREATE TABLE IF NOT EXISTS models(code TEXT NOT NULL,version TEXT NOT "
         "NULL,PRIMARY KEY(code,version))");
    exec("INSERT OR IGNORE INTO models(code,version) "
         "VALUES('piecewise_linear','1.0')");
    exec("CREATE TABLE IF NOT EXISTS calculations(id INTEGER PRIMARY KEY,name "
         "TEXT NOT NULL,created_utc TEXT NOT "
         "NULL,save_key TEXT NOT NULL UNIQUE,snapshot_json TEXT NOT "
         "NULL,result_json TEXT NOT NULL)");
    exec("CREATE TABLE IF NOT EXISTS calculation_inputs(calculation_id INTEGER "
         "NOT NULL REFERENCES "
         "calculations(id),revision_id INTEGER NOT NULL REFERENCES "
         "dataset_revisions(id),PRIMARY "
         "KEY(calculation_id,revision_id))");
    exec("CREATE TABLE IF NOT EXISTS calculation_points(calculation_id INTEGER "
         "NOT NULL REFERENCES calculations(id),seq "
         "INTEGER NOT NULL,x_si REAL NOT NULL,alpha_si REAL NOT NULL,voltage_v "
         "REAL,PRIMARY KEY(calculation_id,seq))");
    exec("CREATE TABLE IF NOT EXISTS calculation_metrics(calculation_id INTEGER "
         "NOT NULL REFERENCES "
         "calculations(id),code TEXT NOT NULL,value REAL,diagnostic TEXT,PRIMARY "
         "KEY(calculation_id,code))");
    exec("INSERT OR IGNORE INTO schema_migrations(version,applied_utc) "
         "VALUES(1,datetime('now'))");
}

Storage::~Storage() {
    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase("med_primary");
}

int Storage::createMaterial(const QString& name,
                            const QString& property,
                            double value,
                            const QString& unit,
                            const QString& source) {
    if (name.trimmed().isEmpty() || property.trimmed().isEmpty() || unit.trimmed().isEmpty()
        || source.trimmed().isEmpty() || !std::isfinite(value))
        throw std::runtime_error("Укажите название, свойство, единицу, источник и конечное значение");
    if (!db.transaction()) throw std::runtime_error("DB transaction failed");
    try {
        QSqlQuery q(db);
        q.prepare("INSERT OR IGNORE INTO sources(citation) VALUES(?)");
        q.addBindValue(source);
        require(q.exec(), q);
        q.prepare("SELECT id FROM sources WHERE citation=?");
        q.addBindValue(source);
        require(q.exec(), q);
        if (!q.next()) throw std::runtime_error("Не удалось найти источник");
        const int sourceId = q.value(0).toInt();

        q.prepare("INSERT OR IGNORE INTO materials(name) VALUES(?)");
        q.addBindValue(name);
        require(q.exec(), q);
        q.prepare("SELECT id FROM materials WHERE name=?");
        q.addBindValue(name);
        require(q.exec(), q);
        if (!q.next()) throw std::runtime_error("Не удалось найти материал");
        const int mid = q.value(0).toInt();

        q.prepare("SELECT id FROM material_properties "
                  "WHERE material_id=? AND property=? LIMIT 1");
        q.addBindValue(mid);
        q.addBindValue(property);
        require(q.exec(), q);
        if (q.next()) {
            const int pid = q.value(0).toInt();
            q.prepare("UPDATE material_properties "
                      "SET value=?,unit=?,source_id=? WHERE id=?");
            q.addBindValue(value);
            q.addBindValue(unit);
            q.addBindValue(sourceId);
            q.addBindValue(pid);
        } else {
            q.prepare("INSERT INTO material_properties"
                      "(material_id,property,value,unit,source_id) "
                      "VALUES(?,?,?,?,?)");
            q.addBindValue(mid);
            q.addBindValue(property);
            q.addBindValue(value);
            q.addBindValue(unit);
            q.addBindValue(sourceId);
        }
        require(q.exec(), q);
        db.commit();
        return mid;
    } catch (...) {
        db.rollback();
        throw;
    }
}

int Storage::createSample(const QString& name,
                          double l,
                          double w,
                          const QString& clamp,
                          const QVector<QPair<int, double>>& layers) {
    if (name.trimmed().isEmpty() || l <= 0 || w <= 0 || layers.isEmpty())
        throw std::runtime_error("Заполните размеры и слои");
    if (!db.transaction()) throw std::runtime_error("DB transaction failed");
    try {
        QSqlQuery q(db);
        q.prepare("INSERT OR IGNORE INTO samples(name) VALUES(?)");
        q.addBindValue(name);
        require(q.exec(), q);
        q.prepare("SELECT id FROM samples WHERE name=?");
        q.addBindValue(name);
        require(q.exec(), q);
        if (!q.next()) throw std::runtime_error("Не удалось найти образец");
        const auto id = q.value(0).toInt();
        q.prepare("INSERT INTO sample_versions(sample_id,version,length_m,width_m,clamping) "
                  "SELECT ?,COALESCE(MAX(version),0)+1,?,?,? FROM sample_versions WHERE sample_id=?");
        q.addBindValue(id);
        q.addBindValue(l);
        q.addBindValue(w);
        q.addBindValue(clamp);
        q.addBindValue(id);
        require(q.exec(), q);
        int vid = q.lastInsertId().toInt();
        for (int i = 0; i < layers.size(); ++i) {
            if (layers[i].second <= 0) throw std::runtime_error("Толщина слоя должна быть положительной");
            q.prepare("INSERT INTO "
                      "sample_layers(sample_version_id,position,material_id,role,"
                      "thickness_m) VALUES(?,?,?,?,?)");
            q.addBindValue(vid);
            q.addBindValue(i + 1);
            q.addBindValue(layers[i].first);
            q.addBindValue(i == layers.size() / 2 ? "piezoelectric" : "magnetostrictive");
            q.addBindValue(layers[i].second);
            require(q.exec(), q);
        }
        db.commit();
        return vid;
    } catch (...) {
        db.rollback();
        throw;
    }
}

MaterialCard Storage::material(int id) const {
    QSqlQuery q(db);
    q.prepare("SELECT m.name,p.property,p.unit,s.citation,p.value FROM materials m "
              "JOIN material_properties p ON p.material_id=m.id "
              "LEFT JOIN sources s ON s.id=p.source_id WHERE m.id=? ORDER BY p.id LIMIT 1");
    q.addBindValue(id);
    require(q.exec(), q);
    if (!q.next()) throw std::runtime_error("Карточка материала недоступна");
    return {q.value(0).toString(),
            q.value(1).toString(),
            q.value(2).toString(),
            q.value(3).toString(),
            q.value(4).toDouble()};
}

SampleCard Storage::sample(int versionId) const {
    QSqlQuery q(db);
    q.prepare("SELECT s.name,v.clamping,v.length_m,v.width_m FROM sample_versions v "
              "JOIN samples s ON s.id=v.sample_id WHERE v.id=?");
    q.addBindValue(versionId);
    require(q.exec(), q);
    if (!q.next()) throw std::runtime_error("Версия образца недоступна");
    SampleCard result{q.value(0).toString(), q.value(1).toString(), q.value(2).toDouble(), q.value(3).toDouble(), {}};
    q.prepare("SELECT material_id,thickness_m FROM sample_layers WHERE sample_version_id=? ORDER BY position");
    q.addBindValue(versionId);
    require(q.exec(), q);
    while (q.next()) result.layers.append({q.value(0).toInt(), q.value(1).toDouble()});
    return result;
}

QVector<QPair<int, QString>> Storage::samples() const {
    QVector<QPair<int, QString>> result;
    QSqlQuery q(db);
    require(q.exec("SELECT sv.id,s.name||' / версия '||sv.version FROM "
                   "sample_versions sv JOIN samples s ON "
                   "s.id=sv.sample_id ORDER BY s.name"),
            q);
    while (q.next()) result.append({q.value(0).toInt(), q.value(1).toString()});
    return result;
}

QVector<QPair<int, QString>> Storage::materials() const {
    QVector<QPair<int, QString>> r;
    QSqlQuery q(db);
    require(q.exec("SELECT id,name FROM materials ORDER BY name"), q);
    while (q.next()) r.append({q.value(0).toInt(), q.value(1).toString()});
    return r;
}

med::Kind seriesKind(const QString& kind) {
    if (kind == "FREQUENCY") return med::Kind::Frequency;
    if (kind == "BIAS_FIELD") return med::Kind::BiasField;
    if (kind == "LAYER_COUNT") return med::Kind::LayerCount;
    throw std::runtime_error("Неизвестный тип зависимости");
}

int Storage::importSeries(const SeriesCard& s, const std::vector<med::Point>& points) {
    if (s.title.trimmed().isEmpty() || s.source.trimmed().isEmpty() || s.origin.trimmed().isEmpty()
        || s.signal.trimmed().isEmpty() || s.conditions.trimmed().isEmpty())
        throw std::runtime_error("Укажите название, источник, происхождение, тип "
                                 "сигнала и условия (или 'неизвестно')");
    if (s.kind != "LAYER_COUNT" && s.sampleId <= 0)
        throw std::runtime_error("Для частоты и подмагничивания требуется образец");
    if (s.kind == "LAYER_COUNT" && s.sampleId <= 0)
        throw std::runtime_error("В прототипе для серии N выберите образец; "
                                 "привязка по каждой точке пока не реализована");
    const auto kind = seriesKind(s.kind);
    if (points.size() < (kind == med::Kind::LayerCount ? 1u : 2u)) throw std::runtime_error("Недостаточно точек");
    for (size_t i = 0; i < points.size(); ++i) {
        if (!std::isfinite(points[i].x) || !std::isfinite(points[i].alpha) || (i && points[i].x <= points[i - 1].x))
            throw std::runtime_error("Неверные или повторяющиеся аргументы");
        if (kind == med::Kind::Frequency && points[i].x <= 0) throw std::runtime_error("Частота должна быть > 0");
        if (kind == med::Kind::LayerCount && (points[i].x <= 0 || std::floor(points[i].x) != points[i].x))
            throw std::runtime_error("N должно быть положительным целым");
    }
    QJsonObject contents{{"title", s.title},
                         {"kind", s.kind},
                         {"source", s.source},
                         {"origin", s.origin},
                         {"signal", s.signal},
                         {"conditions", s.conditions},
                         {"sampleId", s.sampleId},
                         {"xUnit", s.xUnit},
                         {"alphaUnit", s.alphaUnit},
                         {"thicknessM", s.thicknessM},
                         {"acFieldAm", s.acFieldAm},
                         {"fieldKnown", s.fieldKnown}};
    QJsonArray ary;
    for (const auto& p : points) ary.append(QJsonArray{p.x, p.alpha, p.layerSampleId});
    contents["points"] = ary;
    QString hash =
        QCryptographicHash::hash(QJsonDocument(contents).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256)
            .toHex();
    if (!db.transaction()) throw std::runtime_error("DB transaction failed");
    try {
        QSqlQuery q(db);
        q.prepare("INSERT INTO datasets(title) VALUES(?)");
        q.addBindValue(s.title);
        require(q.exec(), q);
        int datasetId = q.lastInsertId().toInt();
        q.prepare("INSERT INTO "
                  "dataset_revisions(dataset_id,version,status,kind,source,origin,"
                  "signal_type,x_unit,alpha_unit,sample_"
                  "version_id,conditions,thickness_m,ac_field_am,field_known,"
                  "content_hash) "
                  "VALUES(?,1,'published',?,?,?,?,?,?,?,?,?,?,?,?)");
        q.addBindValue(datasetId);
        q.addBindValue(s.kind);
        q.addBindValue(s.source);
        q.addBindValue(s.origin);
        q.addBindValue(s.signal);
        q.addBindValue(s.xUnit);
        q.addBindValue(s.alphaUnit);
        q.addBindValue(s.sampleId);
        q.addBindValue(s.conditions);
        q.addBindValue(s.thicknessM);
        q.addBindValue(s.acFieldAm);
        q.addBindValue(s.fieldKnown ? 1 : 0);
        q.addBindValue(hash);
        require(q.exec(), q);
        int revisionId = q.lastInsertId().toInt();
        for (size_t i = 0; i < points.size(); ++i) {
            auto p = points[i];
            q.prepare("INSERT INTO "
                      "dataset_points(revision_id,row_no,x_original,alpha_original,x_"
                      "si,alpha_si,sample_version_id) "
                      "VALUES(?,?,?,?,?,?,?)");
            q.addBindValue(revisionId);
            q.addBindValue(int(i) + 2);
            double originalX = p.x, originalAlpha = p.alpha;
            if (s.xUnit == "kHz")
                originalX /= 1000.0;
            else if (s.xUnit == "MHz")
                originalX /= 1e6;
            else if (s.xUnit == "Oe")
                originalX *= 4.0 * 3.14159265358979323846 / 1000.0;
            if (s.alphaUnit == "V/(cm*Oe)") originalAlpha *= 10.0 / (4.0 * 3.14159265358979323846);
            q.addBindValue(originalX);
            q.addBindValue(originalAlpha);
            q.addBindValue(p.x);
            q.addBindValue(p.alpha);
            q.addBindValue(s.sampleId);
            require(q.exec(), q);
        }
        db.commit();
        return revisionId;
    } catch (...) {
        db.rollback();
        throw;
    }
}

QVector<SeriesCard> Storage::series() const {
    QVector<SeriesCard> list;
    QSqlQuery q(db);
    require(q.exec("SELECT "
                   "r.id,d.title,r.kind,r.source,r.x_unit,r.alpha_unit,r.origin,"
                   "r.signal_type,r.conditions,r.content_"
                   "hash,r.sample_version_id,r.thickness_m,r.ac_field_am,r.field_"
                   "known FROM dataset_revisions r JOIN "
                   "datasets d ON d.id=r.dataset_id WHERE r.status='published' "
                   "ORDER BY r.id DESC"),
            q);
    while (q.next()) {
        SeriesCard s;
        s.id = q.value(0).toInt();
        s.title = q.value(1).toString();
        s.kind = q.value(2).toString();
        s.source = q.value(3).toString();
        s.xUnit = q.value(4).toString();
        s.alphaUnit = q.value(5).toString();
        s.origin = q.value(6).toString();
        s.signal = q.value(7).toString();
        s.conditions = q.value(8).toString();
        s.hash = q.value(9).toString();
        s.sampleId = q.value(10).toInt();
        s.thicknessM = q.value(11).toDouble();
        s.acFieldAm = q.value(12).toDouble();
        s.fieldKnown = q.value(13).toBool();
        list.append(s);
    }
    return list;
}

std::vector<med::Point> Storage::points(int id) const {
    std::vector<med::Point> p;
    QSqlQuery q(db);
    q.prepare("SELECT x_si,alpha_si,sample_version_id FROM dataset_points WHERE "
              "revision_id=? ORDER BY x_si");
    q.addBindValue(id);
    require(q.exec(), q);
    while (q.next()) p.push_back({q.value(0).toDouble(), q.value(1).toDouble(), q.value(2).toInt()});
    return p;
}

int Storage::saveStudy(const QString& name,
                       const QJsonObject& snapshot,
                       const QJsonObject& result,
                       const QString& key) {
    if (name.trimmed().isEmpty()) throw std::runtime_error("Укажите название исследования");
    if (!db.transaction()) throw std::runtime_error("DB transaction failed");
    try {
        QSqlQuery q(db);
        q.prepare("INSERT OR IGNORE INTO "
                  "calculations(name,created_utc,save_key,snapshot_json,result_json) "
                  "VALUES(?,?,?,?,?)");
        q.addBindValue(name);
        q.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
        q.addBindValue(key);
        q.addBindValue(QString::fromUtf8(QJsonDocument(snapshot).toJson(QJsonDocument::Compact)));
        q.addBindValue(QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)));
        require(q.exec(), q);
        q.prepare("SELECT id FROM calculations WHERE save_key=?");
        q.addBindValue(key);
        require(q.exec(), q);
        if (!q.next()) throw std::runtime_error("Не удалось найти сохранённое исследование по ключу");
        int id = q.value(0).toInt();
        int revision = snapshot.value("revisionId").toInt();
        q.prepare("INSERT OR IGNORE INTO "
                  "calculation_inputs(calculation_id,revision_id) VALUES(?,?)");
        q.addBindValue(id);
        q.addBindValue(revision);
        require(q.exec(), q);
        QJsonArray points = result.value("points").toArray();
        for (int i = 0; i < points.size(); ++i) {
            auto v = points[i].toArray();
            q.prepare("INSERT OR IGNORE INTO "
                      "calculation_points(calculation_id,seq,x_si,alpha_si,voltage_v) "
                      "VALUES(?,?,?,?,?)");
            q.addBindValue(id);
            q.addBindValue(i);
            q.addBindValue(v.at(0).toDouble());
            q.addBindValue(v.at(1).toDouble());
            q.addBindValue(v.size() > 2 && !v.at(2).isNull() ? QVariant(v.at(2).toDouble()) : QVariant());
            require(q.exec(), q);
        }
        if (result.contains("maximum")) {
            q.prepare("INSERT OR IGNORE INTO "
                      "calculation_metrics(calculation_id,code,value) "
                      "VALUES(?,'maximum',?)");
            q.addBindValue(id);
            q.addBindValue(result.value("maximum").toDouble());
            require(q.exec(), q);
        }
        db.commit();
        return id;
    } catch (...) {
        db.rollback();
        throw;
    }
}

QVector<StoredStudy> Storage::studies() const {
    QVector<StoredStudy> r;
    QSqlQuery q(db);
    require(q.exec("SELECT id,name,snapshot_json,result_json,created_utc FROM "
                   "calculations ORDER BY id DESC"),
            q);
    while (q.next())
        r.append({q.value(0).toInt(),
                  q.value(1).toString(),
                  q.value(2).toString(),
                  q.value(3).toString(),
                  q.value(4).toString()});
    return r;
}

QString Storage::databasePath() const {
    return db.databaseName();
}

void Storage::backup(const QString& destination) {
    // VACUUM INTO forms a consistent backup even with journal files.
    if (QFile::exists(destination)) throw std::runtime_error("Выберите новый файл резервной копии");
    QSqlQuery q(db);
    QString escaped = destination;
    escaped.replace("'", "''");
    require(q.exec("VACUUM INTO '" + escaped + "'"), q);
}

void Storage::restore(const QString& source) {
    if (source == db.databaseName()) throw std::runtime_error("Нельзя восстановить БД из неё самой");
    QString conn = "med_backup_check";
    {
        auto test = QSqlDatabase::addDatabase("QSQLITE", conn);
        test.setDatabaseName(source);
        test.setConnectOptions("QSQLITE_OPEN_READONLY");
        if (!test.open()) {
            test = QSqlDatabase();
            QSqlDatabase::removeDatabase(conn);
            throw std::runtime_error("Не удалось открыть резервную копию");
        }
        {
            QSqlQuery q(test);
            require(q.exec("PRAGMA integrity_check"), q);
            if (!q.next() || q.value(0).toString() != "ok")
                throw std::runtime_error("INVALID_BACKUP: integrity_check failed");
            require(q.exec("SELECT version FROM schema_migrations ORDER BY version "
                           "DESC LIMIT 1"),
                    q);
            if (!q.next() || q.value(0).toInt() != 1)
                throw std::runtime_error("INVALID_BACKUP: schema version mismatch");
        }
        test.close();
    }
    QSqlDatabase::removeDatabase(conn);
    QString target = db.databaseName();
    db.close();
    QFile::remove(target + ".pre_restore");
    if (!QFile::copy(target, target + ".pre_restore")) {
        db.open();
        throw std::runtime_error("Не удалось сделать страховочную копию");
    }
    QFile::remove(target);
    if (!QFile::copy(source, target)) {
        QFile::copy(target + ".pre_restore", target);
        db.open();
        throw std::runtime_error("Не удалось восстановить файл базы");
    }
    if (!db.open()) {
        QFile::remove(target);
        QFile::copy(target + ".pre_restore", target);
        db.open();
        throw std::runtime_error("База после восстановления не открылась");
    }
    exec("PRAGMA foreign_keys=ON");
}

bool Storage::materialExists(const QString& name) const {
    QSqlQuery q(db);
    q.prepare("SELECT 1 FROM materials WHERE name=? LIMIT 1");
    q.addBindValue(name);
    require(q.exec(), q);
    return q.next();
}

bool Storage::sampleExists(const QString& name) const {
    QSqlQuery q(db);
    q.prepare("SELECT 1 FROM samples WHERE name=? LIMIT 1");
    q.addBindValue(name);
    require(q.exec(), q);
    return q.next();
}

bool Storage::seriesTitleExists(const QString& title) const {
    QSqlQuery q(db);
    q.prepare("SELECT 1 FROM datasets WHERE title=? LIMIT 1");
    q.addBindValue(title);
    require(q.exec(), q);
    return q.next();
}

bool Storage::studyNameExists(const QString& name) const {
    QSqlQuery q(db);
    q.prepare("SELECT 1 FROM calculations WHERE name=? LIMIT 1");
    q.addBindValue(name);
    require(q.exec(), q);
    return q.next();
}