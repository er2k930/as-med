#include "modeling_service.hpp"

#include <QDateTime>
#include <QJsonArray>
#include <QThread>
#include <algorithm>
#include <memory>

namespace {

class CalcWorker {
public:
    static void run(CalculationRun& job,
                    med::Kind kind,
                    const med::Request& request,
                    const std::atomic_bool& cancel,
                    const std::function<void(int, int)>& progress) {
        job.result = med::calculate(job.source, kind, request, &cancel, progress);
    }
};

QJsonObject makeSnapshot(const SeriesCard& series, const std::vector<med::Point>& source, const med::Request& request) {
    QJsonArray points;
    for (const auto& point : source) points.append(QJsonArray{point.x, point.alpha, point.layerSampleId});
    return {{"formatVersion", 1},
            {"revisionId", series.id},
            {"hash", series.hash},
            {"source", series.source},
            {"kind", series.kind},
            {"origin", series.origin},
            {"signal", series.signal},
            {"conditions", series.conditions},
            {"sampleVersionId", series.sampleId},
            {"xUnit", series.xUnit},
            {"alphaUnit", series.alphaUnit},
            {"modelCode", "piecewise_linear"},
            {"modelVersion", "1.0"},
            {"appVersion", "0.1"},
            {"createdUtc", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
            {"thicknessM", series.thicknessM},
            {"acFieldAm", series.fieldKnown ? QJsonValue(series.acFieldAm) : QJsonValue(QJsonValue::Null)},
            {"request",
             QJsonObject{{"a", request.from},
                         {"b", request.to},
                         {"count", request.count},
                         {"single", request.single},
                         {"log", request.logarithmic},
                         {"voltage", request.voltage}}},
            {"sourcePoints", points}};
}

struct CalculationJob {
    CalculationRun run;
    QString error;
};

} // namespace

ModelingService::ModelingService(Storage& storage)
    : store(storage) {}

ModelingService::~ModelingService() {
    if (!worker) return;
    cancelRequested = true;
    worker->wait();
    delete worker;
}

void ModelingService::start(int seriesId, med::Request request) {
    if (worker) throw std::runtime_error("Расчёт уже выполняется");
    if (!seriesId) throw std::runtime_error("Выберите опубликованную серию");

    const auto series = store.series();
    const auto selected =
        std::find_if(series.begin(), series.end(), [seriesId](const SeriesCard& card) { return card.id == seriesId; });
    if (selected == series.end()) throw std::runtime_error("Версия серии недоступна");
    const auto kind = seriesKind(selected->kind);
    if (kind == med::Kind::LayerCount && !request.single)
        throw std::runtime_error("Для серии по числу слоёв выберите одну точку с существующим целым N");
    if (request.voltage && !selected->fieldKnown)
        throw std::runtime_error("Для вычисления U укажите переменное поле Hпер в метаданных серии");
    if (request.voltage && selected->signal != "peak" && selected->signal != "rms")
        throw std::runtime_error("Для вычисления U укажите тип сигнала peak или rms");

    request.thicknessM = selected->thicknessM;
    request.acFieldAm = selected->acFieldAm;
    auto job = std::make_shared<CalculationJob>();
    job->run.kind = selected->kind;
    job->run.source = store.points(seriesId);
    job->run.snapshot = makeSnapshot(*selected, job->run.source, request);
    cancelRequested = false;

    worker = QThread::create([this, job, kind, request] {
        try {
            CalcWorker::run(job->run, kind, request, cancelRequested, [this](int done, int total) {
                QMetaObject::invokeMethod(
                    this,
                    [this, done, total] {
                        if (!cancelRequested) emit progressChanged(done * 100 / total);
                    },
                    Qt::QueuedConnection);
            });
        } catch (const std::exception& error) {
            job->error = QString::fromUtf8(error.what());
        }
    });
    connect(worker, &QThread::finished, this, [this, job] {
        worker->deleteLater();
        worker = nullptr;
        if (cancelRequested)
            emit cancelled();
        else if (!job->error.isEmpty())
            emit failed(job->error);
        else
            emit completed(job->run);
    });
    emit started();
    worker->start();
}

void ModelingService::cancel() {
    if (worker) cancelRequested = true;
}
