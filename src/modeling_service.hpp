#pragma once

#include "storage.hpp"

#include <QObject>
#include <atomic>

class QThread;

struct CalculationRun {
    QString kind;
    QJsonObject snapshot;
    std::vector<med::Point> source;
    med::Result result;
};

class ModelingService : public QObject {
    Q_OBJECT

    Storage& store;
    QThread* worker = nullptr;
    std::atomic_bool cancelRequested{false};

public:
    explicit ModelingService(Storage& storage);
    ~ModelingService() override;

    void start(int seriesId, med::Request request);
    void cancel();

    bool isRunning() const {
        return worker != nullptr;
    }

signals:
    void started();
    void progressChanged(int percent);
    void completed(const CalculationRun& run);
    void failed(const QString& message);
    void cancelled();
};
