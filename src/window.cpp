#include "window.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QPixmap>
#include <QPaintEvent>
#include <QMetaObject>
#include <QInputDialog>
#include <QPainterPath>
#include <QStatusBar>
#include <QStringConverter>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextStream>
#include <QVBoxLayout>
#include <QUuid>
#include <cmath>
#include <algorithm>

static QDoubleSpinBox* spin(double v = 0, double low = -1e12, double high = 1e12, int dec = 8) {
    auto* s = new QDoubleSpinBox;
    s->setRange(low, high);
    s->setDecimals(dec);
    s->setValue(v);
    return s;
}

static QWidget* column(QWidget* a, QWidget* b) {
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->addWidget(a);
    l->addWidget(b);
    return w;
}

Plot::Plot(QWidget* parent)
    : QWidget(parent) {
    setMinimumHeight(290);
    setAutoFillBackground(true);
}

void Plot::showData(std::vector<med::Point> src, std::vector<med::Point> calc, const QString& x, bool log) {
    original = std::move(src);
    calculated = std::move(calc);
    axis = x;
    logAxis = log;
    update();
}

void Plot::savePng(const QString& path) {
    QPixmap pix(size() * devicePixelRatioF());
    pix.setDevicePixelRatio(devicePixelRatioF());
    pix.fill(Qt::white);
    render(&pix);
    if (!pix.save(path, "PNG")) throw std::runtime_error("FILE_ERROR: PNG save failed");
}

void Plot::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), Qt::white);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF box = rect().adjusted(75, 30, -28, -65);
    p.setPen(QPen(QColor("#64748b"), 1));
    p.drawLine(box.bottomLeft(), box.topLeft());
    p.drawLine(box.bottomLeft(), box.bottomRight());
    p.setPen(Qt::black);
    p.drawText(QRectF(box.left(), height() - 44, box.width(), 26), Qt::AlignCenter, axis);
    p.save();
    p.translate(17, box.center().y());
    p.rotate(-90);
    p.drawText(QRectF(-box.height() / 2, -12, box.height(), 24), Qt::AlignCenter, "αE, В/А");
    p.restore();
    if (original.empty() && calculated.empty()) {
        p.drawText(box, Qt::AlignCenter, "Импортируйте серию и запустите расчёт");
        return;
    }
    std::vector<med::Point> all = original;
    all.insert(all.end(), calculated.begin(), calculated.end());
    double xmin = all.front().x, xmax = xmin, ymin = all.front().alpha, ymax = ymin;
    for (auto v : all) {
        xmin = std::min(xmin, v.x);
        xmax = std::max(xmax, v.x);
        ymin = std::min(ymin, v.alpha);
        ymax = std::max(ymax, v.alpha);
    }
    if (xmax == xmin) xmax = xmin + 1;
    if (ymax == ymin) {
        ymin -= 1;
        ymax += 1;
    }
    bool useLog = logAxis && xmin > 0;
    auto tx = [&](double x) {
        return box.left()
               + box.width()
                     * (useLog ? (std::log(x) - std::log(xmin)) / (std::log(xmax) - std::log(xmin))
                               : (x - xmin) / (xmax - xmin));
    };
    auto ty = [&](double y) { return box.bottom() - box.height() * (y - ymin) / (ymax - ymin); };
    p.setPen(QColor("#475569"));
    for (int i = 0; i <= 4; ++i) {
        double t = i / 4.;
        p.drawText(QRectF(box.left() - 70, box.bottom() - t * box.height() - 10, 64, 22),
                   Qt::AlignRight,
                   QString::number(ymin + (ymax - ymin) * t, 'g', 3));
        double xv =
            useLog ? std::exp(std::log(xmin) + (std::log(xmax) - std::log(xmin)) * t) : xmin + (xmax - xmin) * t;
        p.drawText(QRectF(box.left() + box.width() * t - 35, box.bottom() + 8, 70, 22),
                   Qt::AlignCenter,
                   QString::number(xv, 'g', 4));
    }
    if (calculated.size() > 1) {
        p.setPen(QPen(QColor("#2563eb"), 2));
        QPainterPath path;
        path.moveTo(tx(calculated.front().x), ty(calculated.front().alpha));
        for (size_t i = 1; i < calculated.size(); ++i) path.lineTo(tx(calculated[i].x), ty(calculated[i].alpha));
        p.drawPath(path);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#e11d48"));
    for (auto v : original) p.drawEllipse(QPointF(tx(v.x), ty(v.alpha)), 4, 4);
    p.setPen(QColor("#e11d48"));
    p.drawText(box.left() + 8, 17, "● исходные точки");
    p.setPen(QColor("#2563eb"));
    p.drawText(box.left() + 175, 17, "━ расчётная кривая");
}

Window::Window(const QString& path, QWidget* parent)
    : QMainWindow(parent)
    , store(path) {
    setWindowTitle("АС МЭД · исследовательская лаборатория · прототип");
    resize(1250, 850);
    tabs = new QTabWidget;
    setCentralWidget(tabs);
    buildCatalog();
    buildImport();
    buildCalculate();
    buildHistory();
    refresh();
    status("Готово. Данные: " + path);
}

Window::~Window() {
    cancel = true;
    if (calcThread) {
        calcThread->wait();
        delete calcThread;
    }
}

void Window::status(const QString& s) {
    statusBar()->showMessage(s, 15000);
    if (state) state->setText(s);
}

void Window::error(const QString& s) {
    QMessageBox::warning(this, "АС МЭД: ошибка", s);
    status(s);
}

QString Window::axisTitle(const QString& k) const {
    return k == "FREQUENCY" ? "f, Гц" : k == "BIAS_FIELD" ? "H₀, А/м" : "N, слои";
}

void Window::buildCatalog() {
    auto* root = new QWidget;
    auto* layout = new QHBoxLayout(root);
    auto* box1 = new QGroupBox("Материалы");
    auto* a = new QFormLayout(box1);
    materialName = new QLineEdit;
    materialProperty = new QLineEdit("Модуль Юнга");
    materialValue = spin(1);
    materialUnit = new QLineEdit("Па");
    materialSource = new QLineEdit("Учебный ввод");
    a->addRow("Название", materialName);
    a->addRow("Свойство", materialProperty);
    a->addRow("Значение", materialValue);
    a->addRow("Единица", materialUnit);
    a->addRow("Источник", materialSource);
    auto* addMaterial = new QPushButton("Сохранить материал");
    a->addRow(addMaterial);
    connect(addMaterial, &QPushButton::clicked, this, [this] {
        try {
            store.createMaterial(materialName->text(),
                                 materialProperty->text(),
                                 materialValue->value(),
                                 materialUnit->text(),
                                 materialSource->text());
            refresh();
            status("Материал сохранён");
        } catch (const std::exception& e) {
            error(e.what());
        }
    });
    auto* box2 = new QGroupBox("Образец и упорядоченные слои");
    auto* b = new QFormLayout(box2);
    sampleName = new QLineEdit;
    sampleClamp = new QLineEdit("Свободное");
    sampleLength = spin(.02, 0, 100, 7);
    sampleWidth = spin(.01, 0, 100, 7);
    materialSelect = new QComboBox;
    layerThickness = spin(.0005, 0, 100, 8);
    auto* layersView = new QLabel("Слои пока не добавлены");
    layersView->setWordWrap(true);
    b->addRow("Образец", sampleName);
    b->addRow("Длина, м", sampleLength);
    b->addRow("Ширина, м", sampleWidth);
    b->addRow("Закрепление", sampleClamp);
    b->addRow("Материал слоя", materialSelect);
    b->addRow("Толщина слоя, м", layerThickness);
    auto* addLayer = new QPushButton("Добавить слой");
    auto* saveSample = new QPushButton("Сохранить версию образца");
    b->addRow(addLayer);
    b->addRow(layersView);
    b->addRow(saveSample);
    connect(addLayer, &QPushButton::clicked, this, [this, layersView] {
        if (materialSelect->currentIndex() < 0 || layerThickness->value() <= 0) {
            error("Выберите материал и положительную толщину");
            return;
        }
        layers.append({materialSelect->currentData().toInt(), layerThickness->value()});
        layersView->setText(QString("Добавлено слоёв: %1; порядок фиксируется при сохранении").arg(layers.size()));
    });
    connect(saveSample, &QPushButton::clicked, this, [this, layersView] {
        try {
            store.createSample(sampleName->text(),
                               sampleLength->value(),
                               sampleWidth->value(),
                               sampleClamp->text(),
                               layers);
            layers.clear();
            layersView->setText("Слои пока не добавлены");
            refresh();
            status("Версия образца сохранена");
        } catch (const std::exception& e) {
            error(e.what());
        }
    });
    layout->addWidget(box1, 1);
    layout->addWidget(box2, 2);
    layout->addStretch();
    tabs->addTab(root, "1. Материалы и образцы");
}

void Window::buildImport() {
    auto* root = new QWidget;
    auto* l = new QVBoxLayout(root);
    auto* form = new QGroupBox("Метаданные новой серии (публикация после проверки)");
    auto* f = new QFormLayout(form);
    seriesTitle = new QLineEdit("Тестовая частотная серия");
    seriesSource = new QLineEdit("Учебные данные, не измерения");
    seriesConditions = new QLineEdit("H₀ неизвестно; закрепление известно из образца");
    importSample = new QComboBox;
    kind = new QComboBox;
    kind->addItem("Частота αE(f)", "FREQUENCY");
    kind->addItem("Подмагничивание αE(H₀)", "BIAS_FIELD");
    kind->addItem("Количество слоёв αE(N)", "LAYER_COUNT");
    xUnit = new QComboBox;
    alphaUnit = new QComboBox;
    alphaUnit->addItems({"V/A", "V/(cm*Oe)"});
    origin = new QComboBox;
    origin->addItems({"демонстрационные", "измеренные", "оцифрованные", "расчётные"});
    signal = new QComboBox;
    signal->addItems({"unknown", "peak", "rms"});
    thickness = spin(.0005, 0, 100, 8);
    acField = spin(.1, 0, 1e7);
    fieldKnown = new QCheckBox("Hпер известна и задана в А/м");
    f->addRow("Название", seriesTitle);
    f->addRow("Вид", kind);
    f->addRow("Версия образца", importSample);
    f->addRow("Источник / страница", seriesSource);
    f->addRow("Происхождение", origin);
    f->addRow("Тип сигнала", signal);
    f->addRow("Фиксированные условия", seriesConditions);
    f->addRow("Аргумент", xUnit);
    f->addRow("αE", alphaUnit);
    f->addRow("Пьезослой, м", thickness);
    f->addRow("Hпер, А/м", acField);
    f->addRow(fieldKnown);
    auto setUnits = [this] {
        auto old = xUnit->currentText();
        xUnit->clear();
        QString k = kind->currentData().toString();
        if (k == "FREQUENCY")
            xUnit->addItems({"Hz", "kHz", "MHz"});
        else if (k == "BIAS_FIELD")
            xUnit->addItems({"A/m", "Oe"});
        else
            xUnit->addItem("N");
        int ix = xUnit->findText(old);
        if (ix >= 0) xUnit->setCurrentIndex(ix);
    };
    connect(kind, &QComboBox::currentIndexChanged, this, [setUnits](int) { setUnits(); });
    setUnits();
    auto* row = new QHBoxLayout;
    auto* choose = new QPushButton("Открыть CSV (UTF-8)");
    auto* publish = new QPushButton("Проверить и опубликовать");
    row->addWidget(choose);
    row->addWidget(publish);
    row->addStretch();
    connect(choose, &QPushButton::clicked, this, [this] { chooseCsv(); });
    connect(publish, &QPushButton::clicked, this, [this] { importCsv(); });
    csvTable = new QTableWidget;
    csvTable->setColumnCount(3);
    csvTable->setHorizontalHeaderLabels({"Строка", "x (исходное)", "αE (исходное)"});
    csvTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    csvErrors = new QPlainTextEdit;
    csvErrors->setReadOnly(true);
    csvErrors->setMaximumHeight(95);
    csvErrors->setPlaceholderText("Диагностика строк CSV появится здесь");
    l->addWidget(form);
    l->addLayout(row);
    l->addWidget(csvTable, 1);
    l->addWidget(csvErrors);
    tabs->addTab(root, "2. Серии и CSV");
}

void Window::chooseCsv() {
    auto file = QFileDialog::getOpenFileName(this, "Выберите CSV", {}, "CSV (*.csv);;Все файлы (*)");
    if (file.isEmpty()) return;
    importedFile = file;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        error("Не удалось открыть CSV");
        return;
    }
    auto lines = QString::fromUtf8(f.readAll()).split('\n');
    csvTable->setRowCount(0);
    int row = 0;
    for (auto line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        auto c = line.split(';');
        if (c.size() < 2) c = line.split(',');
        if (c.size() < 2) continue;
        csvTable->insertRow(row);
        csvTable->setItem(row, 0, new QTableWidgetItem(QString::number(row + 1)));
        csvTable->setItem(row, 1, new QTableWidgetItem(c[0].trimmed()));
        csvTable->setItem(row, 2, new QTableWidgetItem(c[1].trimmed()));
        ++row;
    }
    csvErrors->setPlainText(
        QString("Загружено строк: %1. Поддерживается простой CSV с ';' или ',' и заголовком x;alpha.").arg(row));
}

void Window::importCsv() {
    if (csvTable->rowCount() == 0) {
        error("Сначала откройте CSV");
        return;
    }
    try {
        auto k = kind->currentData().toString();
        auto type = k == "FREQUENCY"    ? med::Kind::Frequency
                    : k == "BIAS_FIELD" ? med::Kind::BiasField
                                        : med::Kind::LayerCount;
        std::vector<med::Point> p;
        QStringList errs;
        for (int i = 0; i < csvTable->rowCount(); ++i) {
            QString sx = csvTable->item(i, 1)->text().trimmed(), sy = csvTable->item(i, 2)->text().trimmed();
            if (i == 0 && (sx.compare("x", Qt::CaseInsensitive) == 0 || sx.startsWith("x_"))) continue;
            bool okX = false, okY = false;
            double x = sx.toDouble(&okX), y = sy.toDouble(&okY);
            if (!okX || !okY || !std::isfinite(x) || !std::isfinite(y)) {
                errs << QString("Строка %1: поле x или alpha, INVALID_VALUE").arg(i + 1);
                continue;
            }
            try {
                p.push_back({med::xToSi(x, type, xUnit->currentText().toStdString()),
                             med::alphaToSi(y, alphaUnit->currentText().toStdString()),
                             importSample->currentData().toInt()});
            } catch (const std::exception& e) {
                errs << QString("Строка %1: %2").arg(i + 1).arg(e.what());
            }
        }
        std::sort(p.begin(), p.end(), [](auto a, auto b) { return a.x < b.x; });
        for (size_t i = 1; i < p.size(); ++i)
            if (p[i].x == p[i - 1].x) errs << QString("Строка %1: DUPLICATE_ARGUMENT").arg(i + 1);
        if (!errs.isEmpty()) {
            csvErrors->setPlainText(errs.join('\n'));
            error("Ошибки импорта: публикация заблокирована");
            return;
        }
        SeriesCard s;
        s.title = seriesTitle->text();
        s.kind = k;
        s.source = seriesSource->text();
        s.conditions = seriesConditions->text();
        s.sampleId = importSample->currentData().toInt();
        s.xUnit = xUnit->currentText();
        s.alphaUnit = alphaUnit->currentText();
        s.origin = origin->currentText();
        s.signal = signal->currentText();
        s.thicknessM = thickness->value();
        s.acFieldAm = acField->value();
        s.fieldKnown = fieldKnown->isChecked();
        int id = store.importSeries(s, p);
        csvErrors->setPlainText(
            QString("Серия опубликована. RevisionId=%1, точек=%2. Хранение в СИ.").arg(id).arg(p.size()));
        refresh();
        tabs->setCurrentIndex(2);
        status("Серия опубликована");
    } catch (const std::exception& e) {
        error(e.what());
    }
}

void Window::buildCalculate() {
    auto* root = new QWidget;
    auto* l = new QVBoxLayout(root);
    auto* top = new QHBoxLayout;
    seriesSelect = new QComboBox;
    rangeA = spin(100);
    rangeB = spin(300);
    gridCount = new QSpinBox;
    gridCount->setRange(2, 100000);
    gridCount->setValue(101);
    logGrid = new QCheckBox("Логарифмическая сетка");
    singlePoint = new QCheckBox("Одна точка (a)");
    calcVoltage = new QCheckBox("Вычислять U (если допустимо)");
    auto* run = new QPushButton("Рассчитать");
    auto* stop = new QPushButton("Отмена");
    auto* save = new QPushButton("Сохранить исследование");
    auto* exportData = new QPushButton("Экспорт CSV");
    auto* exportPng = new QPushButton("Экспорт PNG");
    auto* compare = new QPushButton("Сравнить с другой серией");
    auto* controls = new QWidget;
    auto* f = new QFormLayout(controls);
    f->addRow("Опубликованная серия", seriesSelect);
    f->addRow("От", rangeA);
    f->addRow("До", rangeB);
    f->addRow("Точек", gridCount);
    f->addRow(logGrid);
    f->addRow(singlePoint);
    f->addRow(calcVoltage);
    f->addRow(run);
    f->addRow(stop);
    f->addRow(save);
    f->addRow(exportData);
    f->addRow(exportPng);
    f->addRow(compare);
    controls->setMaximumWidth(330);
    auto* right = new QWidget;
    auto* r = new QVBoxLayout(right);
    plot = new Plot;
    resultsTable = new QTableWidget;
    resultsTable->setColumnCount(3);
    resultsTable->setHorizontalHeaderLabels({"x, СИ", "αE, В/А", "U, В"});
    resultsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    metricsLabel = new QLabel("Максимум и добротность появятся после расчёта");
    metricsLabel->setWordWrap(true);
    progress = new QProgressBar;
    progress->setRange(0, 100);
    state = new QLabel("Готово");
    r->addWidget(plot, 3);
    r->addWidget(resultsTable, 2);
    r->addWidget(metricsLabel);
    r->addWidget(progress);
    r->addWidget(state);
    top->addWidget(controls);
    top->addWidget(right, 1);
    l->addLayout(top);
    tabs->addTab(root, "3. Расчёт и график");
    connect(seriesSelect, &QComboBox::currentIndexChanged, this, [this](int) {
        int id = seriesSelect->currentData().toInt();
        if (!id) return;
        try {
            auto p = store.points(id);
            rangeA->setValue(p.front().x);
            rangeB->setValue(p.back().x);
            plot->showData(p,
                           {},
                           axisTitle([&] {
                               auto ss = store.series();
                               auto it =
                                   std::find_if(ss.begin(), ss.end(), [id](const SeriesCard& s) { return s.id == id; });
                               return it == ss.end() ? QString("FREQUENCY") : it->kind;
                           }()),
                           false);
        } catch (...) {}
    });
    connect(run, &QPushButton::clicked, this, [this] { calculate(); });
    connect(stop, &QPushButton::clicked, this, [this] {
        cancel = true;
        status("Отмена запрошена");
    });
    connect(save, &QPushButton::clicked, this, [this] { saveStudy(); });
    connect(exportData, &QPushButton::clicked, this, [this] { exportCsv(); });
    connect(exportPng, &QPushButton::clicked, this, [this] {
        auto f = QFileDialog::getSaveFileName(this, "График PNG", {}, "PNG (*.png)");
        if (f.isEmpty()) return;
        try {
            plot->savePng(f);
            status("PNG сохранён");
        } catch (const std::exception& e) {
            error(e.what());
        }
    });
    connect(compare, &QPushButton::clicked, this, [this] { compareSeries(); });
}

void Window::calculate() {
    if (calcThread) {
        error("Расчёт уже выполняется");
        return;
    }
    int id = seriesSelect->currentData().toInt();
    if (!id) {
        error("Нет опубликованной серии");
        return;
    }
    try {
        auto ss = store.series();
        auto it = std::find_if(ss.begin(), ss.end(), [id](const SeriesCard& s) { return s.id == id; });
        if (it == ss.end()) throw std::runtime_error("Версия недоступна");
        runSeries = *it;
        runSource = store.points(id);
        auto k = runSeries.kind == "FREQUENCY"    ? med::Kind::Frequency
                 : runSeries.kind == "BIAS_FIELD" ? med::Kind::BiasField
                                                  : med::Kind::LayerCount;
        if (k == med::Kind::LayerCount && !singlePoint->isChecked())
            throw std::runtime_error("Для серии N выберите одну точку и существующее целое N");
        med::Request req;
        req.from = rangeA->value();
        req.to = rangeB->value();
        req.count = gridCount->value();
        req.single = singlePoint->isChecked();
        req.logarithmic = logGrid->isChecked();
        req.voltage = calcVoltage->isChecked();
        req.thicknessM = runSeries.thicknessM;
        req.acFieldAm = runSeries.acFieldAm;
        if (req.voltage && !runSeries.fieldKnown)
            throw std::runtime_error("VOLTAGE_UNAVAILABLE: Hпер неизвестно. Отредактируйте метаданные новой серии");
        if (req.voltage && runSeries.signal == "unknown")
            throw std::runtime_error("VOLTAGE_UNAVAILABLE: тип сигнала (peak/rms) не установлен");
        QJsonArray src;
        for (auto p : runSource) src.append(QJsonArray{p.x, p.alpha, p.layerSampleId});
        lastSnapshot = {{"formatVersion", 1},
                        {"revisionId", id},
                        {"hash", runSeries.hash},
                        {"source", runSeries.source},
                        {"kind", runSeries.kind},
                        {"origin", runSeries.origin},
                        {"signal", runSeries.signal},
                        {"conditions", runSeries.conditions},
                        {"sampleVersionId", runSeries.sampleId},
                        {"xUnit", runSeries.xUnit},
                        {"alphaUnit", runSeries.alphaUnit},
                        {"modelCode", "piecewise_linear"},
                        {"modelVersion", "1.0"},
                        {"appVersion", "0.1"},
                        {"createdUtc", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
                        {"thicknessM", runSeries.thicknessM},
                        {"acFieldAm", runSeries.acFieldAm},
                        {"request",
                         QJsonObject{{"a", req.from},
                                     {"b", req.to},
                                     {"count", req.count},
                                     {"single", req.single},
                                     {"log", req.logarithmic},
                                     {"voltage", req.voltage}}},
                        {"sourcePoints", src}};
        saveKey = QUuid::createUuid().toString(QUuid::WithoutBraces);
        lastResult = {};
        cancel = false;
        progress->setValue(0);
        status("Расчёт");
        auto points = runSource;
        calcThread = QThread::create([this, points, k, req] {
            try {
                auto res = med::calculate(points, k, req, &cancel, [this](int done, int total) {
                    QMetaObject::invokeMethod(
                        this,
                        [this, done, total] { progress->setValue(done * 100 / total); },
                        Qt::QueuedConnection);
                });
                QMetaObject::invokeMethod(
                    this,
                    [this, res = std::move(res)]() mutable {
                        if (!cancel)
                            finishCalculation(std::move(res));
                        else
                            status("Отменено");
                    },
                    Qt::QueuedConnection);
            } catch (const std::exception& e) {
                QString what = e.what();
                QMetaObject::invokeMethod(
                    this,
                    [this, what] {
                        if (what != "CANCELLED")
                            error(what);
                        else
                            status("Отменено");
                    },
                    Qt::QueuedConnection);
            }
        });
        connect(calcThread, &QThread::finished, this, [this] {
            auto* thread = calcThread;
            calcThread = nullptr;
            thread->deleteLater();
        });
        calcThread->start();
    } catch (const std::exception& e) {
        error(e.what());
    }
}

void Window::finishCalculation(med::Result result) {
    runResult = std::move(result);
    runPoints = runResult.points;
    QJsonArray pts;
    resultsTable->setRowCount(std::min(500, int(runPoints.size())));
    for (int i = 0; i < int(runPoints.size()); ++i) {
        QJsonArray p{runPoints[i].x, runPoints[i].alpha};
        if (!runResult.voltage.empty())
            p.append(runResult.voltage[i]);
        else
            p.append(QJsonValue::Null);
        pts.append(p);
        if (i < 500) {
            resultsTable->setItem(i, 0, new QTableWidgetItem(QString::number(runPoints[i].x, 'g', 12)));
            resultsTable->setItem(i, 1, new QTableWidgetItem(QString::number(runPoints[i].alpha, 'g', 12)));
            resultsTable->setItem(
                i,
                2,
                new QTableWidgetItem(runResult.voltage.empty() ? "—" : QString::number(runResult.voltage[i], 'g', 12)));
        }
    }
    lastResult = {{"points", pts},
                  {"maximum", runResult.maximum.alpha},
                  {"maximumX", runResult.maximum.x},
                  {"qDiagnostic", QString::fromStdString(runResult.qDiagnostic)}};
    if (runResult.q) lastResult["q"] = *runResult.q;
    plot->showData(runSource, runPoints, axisTitle(runSeries.kind), logGrid->isChecked());
    metricsLabel->setText(QString("Максимум: αE=%1 В/А при x=%2. %3. %4")
                              .arg(runResult.maximum.alpha, 0, 'g', 8)
                              .arg(runResult.maximum.x, 0, 'g', 8)
                              .arg(runResult.q ? "Q=" + QString::number(*runResult.q, 'g', 8)
                                               : QString::fromStdString(runResult.qDiagnostic))
                              .arg(runSeries.conditions));
    status(QString("Готово: %1 точек (таблица показывает первые 500)").arg(runPoints.size()));
}

void Window::saveStudy() {
    if (lastResult.isEmpty()) {
        error("Сначала выполните расчёт");
        return;
    }
    bool ok = false;
    QString name =
        QInputDialog::getText(this, "Сохранение исследования", "Название", QLineEdit::Normal, "Исследование", &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    try {
        int id = store.saveStudy(name, lastSnapshot, lastResult, saveKey);
        status(QString("Сохранено исследование #%1").arg(id));
        refresh();
    } catch (const std::exception& e) {
        error(e.what());
    }
}

void Window::exportCsv() {
    if (lastResult.isEmpty()) {
        error("Нет расчёта");
        return;
    }
    QString file = QFileDialog::getSaveFileName(this, "Экспорт расчёта", {}, "CSV (*.csv)");
    if (file.isEmpty()) return;
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        error("Нельзя записать CSV");
        return;
    }
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);
    out << "AS_MED;1;calculation\n";
    QString metadata = QString::fromUtf8(
        QJsonDocument(
            QJsonObject{
                {"snapshot", lastSnapshot},
                {"resultMetrics", QJsonObject{{"maximum", lastResult.value("maximum")}, {"q", lastResult.value("q")}}}})
            .toJson(QJsonDocument::Compact));
    metadata.replace('"', "\"\"");
    out << "metadata;\"" << metadata << "\"\n";
    out << "x_si;alpha_si;voltage_v\n";
    for (auto v : lastResult.value("points").toArray()) {
        auto p = v.toArray();
        out << QString::number(p[0].toDouble(), 'g', 17) << ';' << QString::number(p[1].toDouble(), 'g', 17) << ';'
            << (p[2].isNull() ? "" : QString::number(p[2].toDouble(), 'g', 17)) << '\n';
    }
    status("CSV экспортирован");
}

void Window::compareSeries() {
    auto ss = store.series();
    if (ss.size() < 2) {
        error("Для сравнения нужны две серии");
        return;
    }
    QStringList items;
    for (auto s : ss)
        if (s.id != runSeries.id) items << QString("%1: %2").arg(s.id).arg(s.title);
    bool ok = false;
    QString selected = QInputDialog::getItem(this, "Сравнение", "Вторая серия", items, 0, false, &ok);
    if (!ok || selected.isEmpty()) return;
    int id = selected.section(':', 0, 0).toInt();
    auto other = std::find_if(ss.begin(), ss.end(), [id](const SeriesCard& s) { return s.id == id; });
    if (other == ss.end()) return;
    if (lastResult.isEmpty()) {
        error("Сначала рассчитайте первую серию");
        return;
    }
    if (other->kind != runSeries.kind || other->sampleId != runSeries.sampleId
        || other->conditions != runSeries.conditions || other->signal != runSeries.signal) {
        error("METRICS_UNAVAILABLE: тип, образец, условия или определение сигнала не совпадают");
        return;
    }
    auto p = store.points(other->id);
    auto k = other->kind == "FREQUENCY"    ? med::Kind::Frequency
             : other->kind == "BIAS_FIELD" ? med::Kind::BiasField
                                           : med::Kind::LayerCount;
    std::vector<std::pair<double, double>> pairs;
    for (auto v : runPoints)
        if (v.x >= p.front().x && v.x <= p.back().x) {
            try {
                pairs.push_back({v.alpha, med::interpolate(p, v.x, k)});
            } catch (...) {}
        }
    try {
        auto m = med::metrics(pairs);
        QMessageBox::information(this,
                                 "Метрики сравнения",
                                 QString("Совпадающих точек: %1\nRMSE: %2 В/А\nМакс. абсолютная ошибка: %3 В/А")
                                     .arg(int(pairs.size()))
                                     .arg(m.rmse, 0, 'g', 9)
                                     .arg(m.maxAbsoluteError, 0, 'g', 9));
    } catch (const std::exception& e) {
        error(e.what());
    }
}

void Window::buildHistory() {
    auto* root = new QWidget;
    auto* l = new QVBoxLayout(root);
    historyTable = new QTableWidget;
    historyTable->setColumnCount(3);
    historyTable->setHorizontalHeaderLabels({"ID", "Название", "UTC"});
    historyTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    studyInfo = new QPlainTextEdit;
    studyInfo->setReadOnly(true);
    auto* buttons = new QHBoxLayout;
    auto* open = new QPushButton("Открыть снимок и результат");
    auto* backup = new QPushButton("Резервная копия");
    auto* restore = new QPushButton("Восстановить БД");
    buttons->addWidget(open);
    buttons->addWidget(backup);
    buttons->addWidget(restore);
    l->addWidget(historyTable);
    l->addLayout(buttons);
    l->addWidget(studyInfo);
    tabs->addTab(root, "4. История и копии");
    connect(open, &QPushButton::clicked, this, [this] {
        int row = historyTable->currentRow();
        if (row < 0) return;
        int id = historyTable->item(row, 0)->text().toInt();
        for (auto s : store.studies())
            if (s.id == id) {
                auto obj = QJsonObject{{"snapshot", QJsonDocument::fromJson(s.snapshot.toUtf8()).object()},
                                       {"result", QJsonDocument::fromJson(s.result.toUtf8()).object()}};
                studyInfo->setPlainText(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented)));
                break;
            }
    });
    connect(backup, &QPushButton::clicked, this, [this] {
        QString p = QFileDialog::getSaveFileName(this, "Создать резервную копию", {}, "SQLite (*.sqlite)");
        if (p.isEmpty()) return;
        try {
            store.backup(p);
            status("Резервная копия создана");
        } catch (const std::exception& e) {
            error(e.what());
        }
    });
    connect(restore, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, "Подтверждение", "Заменить рабочую БД резервной копией?") != QMessageBox::Yes)
            return;
        QString p = QFileDialog::getOpenFileName(this, "Выберите копию", {}, "SQLite (*.sqlite);;Все файлы (*)");
        if (p.isEmpty()) return;
        try {
            store.restore(p);
            refresh();
            status("БД восстановлена. Страховочная копия: *.pre_restore");
        } catch (const std::exception& e) {
            error(e.what());
        }
    });
}

void Window::refresh() {
    auto refill = [](QComboBox* c, const QVector<QPair<int, QString>>& v) {
        if (!c) return;
        int prev = c->currentData().toInt();
        c->blockSignals(true);
        c->clear();
        for (auto x : v) c->addItem(x.second, x.first);
        int idx = c->findData(prev);
        if (idx >= 0) c->setCurrentIndex(idx);
        c->blockSignals(false);
    };
    refill(materialSelect, store.materials());
    refill(sampleSelect, store.samples());
    refill(importSample, store.samples());
    if (seriesSelect) {
        int prev = seriesSelect->currentData().toInt();
        seriesSelect->blockSignals(true);
        seriesSelect->clear();
        for (auto s : store.series())
            seriesSelect->addItem(QString("#%1 · %2 · %3").arg(s.id).arg(s.title).arg(s.kind), s.id);
        int idx = seriesSelect->findData(prev);
        if (idx >= 0) seriesSelect->setCurrentIndex(idx);
        seriesSelect->blockSignals(false);
        if (seriesSelect->count()) {
            auto p = store.points(seriesSelect->currentData().toInt());
            rangeA->setValue(p.front().x);
            rangeB->setValue(p.back().x);
        }
    }
    if (historyTable) {
        auto studies = store.studies();
        historyTable->setRowCount(studies.size());
        for (int i = 0; i < studies.size(); ++i) {
            historyTable->setItem(i, 0, new QTableWidgetItem(QString::number(studies[i].id)));
            historyTable->setItem(i, 1, new QTableWidgetItem(studies[i].name));
            historyTable->setItem(i, 2, new QTableWidgetItem(studies[i].created));
        }
    }
}
