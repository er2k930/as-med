#include "window.hpp"
#include "calculation_csv.hpp"
#include "plot.hpp"
#include <QApplication>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QInputDialog>
#include <QStatusBar>
#include <QStringConverter>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QUuid>
#include <cmath>
#include <algorithm>
#include <map>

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

Window::Window(const QString& path, QWidget* parent)
    : QMainWindow(parent)
    , store(path)
    , modeling(store) {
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

void Window::status(const QString& s) {
    statusBar()->showMessage(s, 15000);
    if (state) state->setText(s);
}

void Window::error(const QString& s) {
    QMessageBox::warning(this, "АС МЭД: ошибка", s);
    status(s);
}

QString Window::axisTitle(const QString& k) const {
    if (k == "FREQUENCY") return "Частота f, Гц";
    if (k == "BIAS_FIELD") return "Подмагничивание H₀, А/м";
    return "Число слоёв N";
}

void Window::buildCatalog() {
    auto* root = new QWidget;
    auto* layout = new QHBoxLayout(root);
    auto* box1 = new QGroupBox("Материалы");
    auto* a = new QFormLayout(box1);
    materialName = new QLineEdit;
    materialProperty = new QLineEdit;
    materialProperty->setPlaceholderText("Например: модуль Юнга");
    materialValue = spin(1);
    materialUnit = new QLineEdit("Па");
    materialSource = new QLineEdit("Учебный ввод");
    materialCard = new QComboBox;
    auto* openMaterial = new QPushButton("Открыть материал");
    a->addRow("Каталог", materialCard);
    a->addRow(openMaterial);
    connect(openMaterial, &QPushButton::clicked, this, [this] {
        try {
            const auto card = store.material(materialCard->currentData().toInt());
            materialName->setText(card.name);
            materialProperty->setText(card.property);
            materialValue->setValue(card.value);
            materialUnit->setText(card.unit);
            materialSource->setText(card.source);
        } catch (const std::exception& e) {
            error(QString::fromUtf8(e.what()));
        }
    });
    a->addRow("Название", materialName);
    a->addRow("Свойство", materialProperty);
    a->addRow("Значение", materialValue);
    a->addRow("Единица", materialUnit);
    a->addRow("Источник", materialSource);
    auto* addMaterial = new QPushButton("Сохранить материал");
    a->addRow(addMaterial);
    connect(addMaterial, &QPushButton::clicked, this, [this] {
        try {
            const auto name = materialName->text().trimmed();
            if (name.isEmpty()) {
                error("Укажите название материала");
                return;
            }
            if (store.materialExists(name)
                && QMessageBox::question(this,
                                         "Материал уже существует",
                                         QString("Материал «%1» уже есть в каталоге.\n"
                                                 "Обновить его свойство «%2»?")
                                             .arg(name, materialProperty->text()),
                                         QMessageBox::Yes | QMessageBox::No)
                       != QMessageBox::Yes)
                return;
            const auto id = store.createMaterial(name,
                                                 materialProperty->text(),
                                                 materialValue->value(),
                                                 materialUnit->text(),
                                                 materialSource->text());
            refresh();
            materialCard->setCurrentIndex(materialCard->findData(id));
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
    sampleSelect = new QComboBox;
    auto* openSample = new QPushButton("Открыть образец");
    b->addRow("Каталог версий", sampleSelect);
    b->addRow(openSample);
    layerThickness = spin(.0005, 0, 100, 8);
    auto* layersContainer = new QWidget;
    layersContainer->setObjectName("layersContainer");
    auto* layersLayout = new QVBoxLayout(layersContainer);
    layersLayout->setContentsMargins(0, 0, 0, 0);
    layersLayout->setSpacing(5);
    b->addRow("Образец", sampleName);
    b->addRow("Длина, м", sampleLength);
    b->addRow("Ширина, м", sampleWidth);
    b->addRow("Закрепление", sampleClamp);
    b->addRow("Материал слоя", materialSelect);
    b->addRow("Толщина слоя, м", layerThickness);
    auto* addLayer = new QPushButton("Добавить слой");
    auto* saveSample = new QPushButton("Сохранить версию образца");
    b->addRow(addLayer);
    b->addRow("Добавленные слои", layersContainer);
    b->addRow(saveSample);
    connect(openSample, &QPushButton::clicked, this, [this] {
        try {
            auto card = store.sample(sampleSelect->currentData().toInt());
            sampleName->setText(card.name);
            sampleLength->setValue(card.length);
            sampleWidth->setValue(card.width);
            sampleClamp->setText(card.clamp);
            layers = std::move(card.layers);
            refreshLayers();
        } catch (const std::exception& e) {
            error(QString::fromUtf8(e.what()));
        }
    });
    connect(addLayer, &QPushButton::clicked, this, [this] {
        if (materialSelect->currentIndex() < 0 || layerThickness->value() <= 0) {
            error("Выберите материал и положительную толщину");
            return;
        }
        layers.append({materialSelect->currentData().toInt(), layerThickness->value()});
        refreshLayers();
    });
    connect(saveSample, &QPushButton::clicked, this, [this] {
        try {
            const auto name = sampleName->text().trimmed();
            if (name.isEmpty()) {
                error("Укажите название образца");
                return;
            }
            if (store.sampleExists(name)
                && QMessageBox::question(this,
                                         "Образец уже существует",
                                         QString("Образец «%1» уже есть в каталоге.\n"
                                                 "Создать новую версию?")
                                             .arg(name),
                                         QMessageBox::Yes | QMessageBox::No)
                       != QMessageBox::Yes)
                return;
            const auto id =
                store.createSample(name, sampleLength->value(), sampleWidth->value(), sampleClamp->text(), layers);
            layers.clear();
            refreshLayers();
            refresh();
            sampleSelect->setCurrentIndex(sampleSelect->findData(id));
            status("Версия образца сохранена");
        } catch (const std::exception& e) {
            error(e.what());
        }
    });
    layout->addWidget(box1, 1);
    layout->addWidget(box2, 2);
    layout->addStretch();
    tabs->addTab(root, "1. Материалы и образцы");
    refreshLayers();
}

void Window::refreshLayers() {
    auto* container = tabs->widget(0)->findChild<QWidget*>("layersContainer");
    if (!container) return;
    auto* layout = qobject_cast<QVBoxLayout*>(container->layout());
    if (!layout) return;
    while (auto* item = layout->takeAt(0)) {
        if (auto* widget = item->widget()) widget->deleteLater();
        delete item;
    }
    if (layers.isEmpty()) {
        layout->addWidget(new QLabel("Слои пока не добавлены", container));
        return;
    }
    const auto materials = store.materials();
    for (int index = 0; index < layers.size(); ++index) {
        const auto layer = layers[index];
        QString name = QString("Материал ID %1").arg(layer.first);
        for (const auto& material : materials) {
            if (material.first == layer.first) { name = material.second; break; }
        }
        auto* row = new QWidget(container);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->addWidget(new QLabel(QString("%1. %2 — %3 м").arg(index + 1).arg(name).arg(layer.second, 0, 'g', 8), row), 1);
        auto* remove = new QPushButton("Удалить", row);
        rowLayout->addWidget(remove);
        layout->addWidget(row);
        connect(remove, &QPushButton::clicked, this, [this, index] {
            if (index < 0 || index >= layers.size()) return;
            layers.removeAt(index);
            refreshLayers();
            status("Слой удалён из редактируемого списка");
        });
    }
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
    auto* clear = new QPushButton("Очистить серию");
    auto* addPoint = new QPushButton("Добавить точку");
    auto* removePoint = new QPushButton("Удалить точку");
    row->addWidget(choose);
    row->addWidget(addPoint);
    row->addWidget(removePoint);
    row->addWidget(publish);
    row->addWidget(clear);
    row->addStretch();
    connect(choose, &QPushButton::clicked, this, [this] { chooseCsv(); });
    connect(publish, &QPushButton::clicked, this, [this] { importCsv(); });
    connect(clear, &QPushButton::clicked, this, [this] {
        clearImportForm();
        csvErrors->setPlainText("Неопубликованная серия удалена из просмотра. Можно загрузить другой CSV.");
        status("Форма серии очищена");
    });
    csvTable = new QTableWidget;
    csvTable->setColumnCount(3);
    csvTable->setHorizontalHeaderLabels({"Строка", "x (исходное)", "αE (исходное)"});
    csvTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    csvTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    csvTable->setSelectionMode(QAbstractItemView::SingleSelection);
    csvTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                              | QAbstractItemView::AnyKeyPressed);
    connect(addPoint, &QPushButton::clicked, this, [this] {
        const int rowIndex = csvTable->rowCount();
        csvTable->insertRow(rowIndex);
        auto* number = new QTableWidgetItem(QString::number(rowIndex + 1));
        number->setData(Qt::UserRole, rowIndex + 1);
        number->setFlags(number->flags() & ~Qt::ItemIsEditable);
        csvTable->setItem(rowIndex, 0, number);
        csvTable->setItem(rowIndex, 1, new QTableWidgetItem);
        csvTable->setItem(rowIndex, 2, new QTableWidgetItem);
        csvTable->setCurrentCell(rowIndex, 1);
        csvTable->editItem(csvTable->item(rowIndex, 1));
        csvErrors->setPlainText("Введите аргумент x и значение αE. Двойной щелчок позволяет изменить ячейку.");
    });
    connect(removePoint, &QPushButton::clicked, this, [this] {
        const int rowIndex = csvTable->currentRow();
        if (rowIndex < 0 || rowIndex >= csvTable->rowCount()) {
            error("Сначала выберите строку с точкой для удаления");
            return;
        }
        csvTable->removeRow(rowIndex);
        // Номера строк после ручного удаления должны соответствовать видимой таблице.
        for (int i = 0; i < csvTable->rowCount(); ++i) {
            auto* number = csvTable->item(i, 0);
            if (!number) {
                number = new QTableWidgetItem;
                number->setFlags(number->flags() & ~Qt::ItemIsEditable);
                csvTable->setItem(i, 0, number);
            }
            number->setText(QString::number(i + 1));
            number->setData(Qt::UserRole, i + 1);
        }
        csvErrors->setPlainText(QString("Точка удалена. Осталось точек: %1.").arg(csvTable->rowCount()));
    });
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

void Window::clearImportForm() {
    csvTable->setRowCount(0);
    seriesTitle->clear();
    seriesSource->clear();
    seriesConditions->clear();
    kind->setCurrentIndex(0);
    importSample->setCurrentIndex(-1);
    xUnit->setCurrentIndex(0);
    alphaUnit->setCurrentIndex(0);
    origin->setCurrentIndex(0);
    signal->setCurrentIndex(0);
    thickness->setValue(0);
    acField->setValue(0);
    fieldKnown->setChecked(false);
    csvErrors->clear();
}

void Window::chooseCsv() {
    const auto file = QFileDialog::getOpenFileName(this, "Выберите CSV", {}, "CSV (*.csv);;Все файлы (*)");
    if (file.isEmpty()) return;
    csvTable->setRowCount(0);
    csvErrors->clear();
    try {
        QFile input(file);
        if (!input.open(QIODevice::ReadOnly)) throw std::runtime_error("Не удалось открыть CSV");
        QStringDecoder utf8(QStringDecoder::Utf8);
        const QString contents = utf8.decode(input.readAll());
        if (input.error() != QFileDevice::NoError || utf8.hasError())
            throw std::runtime_error("Не удалось прочитать CSV в кодировке UTF-8");

        if (contents.startsWith("AS_MED;") || contents.startsWith(QString(QChar::ByteOrderMark) + "AS_MED;")) {
            openCalculationCsv(contents);
            return;
        }
        const auto rows = readSeriesCsv(contents);
        csvTable->setRowCount(int(rows.size()));
        for (int i = 0; i < csvTable->rowCount(); ++i) {
            const auto& row = rows[i];
            auto* number = new QTableWidgetItem(QString::number(row.line));
            number->setData(Qt::UserRole, row.line);
            number->setFlags(number->flags() & ~Qt::ItemIsEditable);
            csvTable->setItem(i, 0, number);
            for (int col = 0; col < 2; ++col)
                csvTable->setItem(i, col + 1, new QTableWidgetItem(row.fields.value(col).trimmed()));
        }
        csvErrors->setPlainText(
            !rows.empty() ? QString("Загружено строк: %1. Можно редактировать точки перед публикацией.").arg(rows.size())
                          : QString("В CSV нет данных. Можно добавить точки вручную."));
    } catch (const std::exception& e) {
        csvErrors->setPlainText(QString::fromUtf8(e.what()));
        error(QString::fromUtf8(e.what()));
    }
}

void Window::openCalculationCsv(const QString& contents) {
    if (modeling.isRunning()) throw std::runtime_error("Дождитесь завершения текущего расчёта");
    auto calculation = readCalculationCsv(contents);
    clearCalculation();
    importedCsvMetadata = std::move(calculation.metadata);
    lastSnapshot = importedCsvMetadata.value("snapshot").toObject();
    lastResult = importedCsvMetadata.value("resultMetrics").toObject();
    const auto warnings = importedCsvMetadata.value("warnings");
    if (warnings.isArray()) lastResult["warnings"] = warnings;
    lastResult["points"] = std::move(calculation.points);
    showStoredResult(false);
    metricsLabel->setText("Результат открыт из CSV. " + metricsLabel->text());
    csvErrors->setPlainText("Результат расчёта открыт на вкладке «Расчёт и график»");
    calculationViews->setCurrentIndex(0);
    tabs->setCurrentWidget(calculationViews);
}

void Window::importCsv() {
    if (csvTable->rowCount() == 0) {
        error("Таблица точек пуста. Откройте CSV или добавьте точки вручную.");
        return;
    }
    try {
        const auto k = kind->currentData().toString();
        const auto type = seriesKind(k);
        const auto argumentUnit = xUnit->currentText().toStdString();
        const auto coefficientUnit = alphaUnit->currentText().toStdString();
        const auto sample = importSample->currentData().toInt();
        std::vector<med::Point> p;
        QStringList errs;
        std::map<double, int> physicalRows;
        for (int i = 0; i < csvTable->rowCount(); ++i) {
            const auto* xItem = csvTable->item(i, 1);
            const auto* yItem = csvTable->item(i, 2);
            const auto sx = xItem ? xItem->text().trimmed() : QString{};
            const auto sy = yItem ? yItem->text().trimmed() : QString{};
            if (i == 0 && (sx.compare("x", Qt::CaseInsensitive) == 0 || sx == "x_si" || sx == "x_original")
                && (sy.compare("alpha", Qt::CaseInsensitive) == 0 || sy == "alpha_si" || sy == "alpha_original"))
                continue;
            const auto* rowItem = csvTable->item(i, 0);
            const int row = rowItem && rowItem->data(Qt::UserRole).toInt() > 0
                                ? rowItem->data(Qt::UserRole).toInt() : i + 1;
            const auto diagnose = [&](const QString& field, const QString& reason) {
                errs << QString("Строка %1: поле %2. %3").arg(row).arg(field, reason);
            };
            bool okX = false, okY = false;
            // В ручном вводе допускаются как точка, так и запятая в десятичных дробях.
            const double x = QString(sx).replace(',', '.').toDouble(&okX);
            const double y = QString(sy).replace(',', '.').toDouble(&okY);
            if (!okX || !std::isfinite(x)) diagnose("x", "ожидается конечное число");
            if (!okY || !std::isfinite(y)) diagnose("alpha", "ожидается конечное число");
            if (!okX || !okY || !std::isfinite(x) || !std::isfinite(y)) continue;
            const double convertedX = med::xToSi(x, type, argumentUnit);
            const double convertedY = med::alphaToSi(y, coefficientUnit);
            if (!std::isfinite(convertedX) || (type == med::Kind::Frequency && convertedX <= 0)
                || (type == med::Kind::LayerCount && (convertedX < 1 || std::floor(convertedX) != convertedX))) {
                diagnose("x",
                         type == med::Kind::LayerCount ? "N должно быть положительным целым числом"
                                                       : "недопустимое значение аргумента в СИ");
                continue;
            }
            if (!std::isfinite(convertedY)) {
                diagnose("alpha", "значение в СИ вышло за пределы диапазона");
                continue;
            }
            const auto [first, inserted] = physicalRows.emplace(convertedX, row);
            if (!inserted) {
                diagnose("x", QString("аргумент уже указан в строке %1").arg(first->second));
                continue;
            }
            p.push_back({convertedX, convertedY, sample});
        }
        std::sort(p.begin(), p.end(), [](const auto& a, const auto& b) { return a.x < b.x; });
        if (p.empty() && errs.isEmpty())
            errs << "Нет числовых точек для публикации. Введите хотя бы одну точку.";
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
        if (store.seriesTitleExists(s.title)
            && QMessageBox::question(this,
                                     "Серия уже существует",
                                     QString("Серия «%1» уже опубликована.\n"
                                             "Опубликовать ещё одну с тем же названием?")
                                         .arg(s.title),
                                     QMessageBox::Yes | QMessageBox::No)
                   != QMessageBox::Yes)
            return;
        int id = store.importSeries(s, p);
        csvErrors->setPlainText(
            QString("Серия опубликована. RevisionId=%1, точек=%2. Хранение в СИ.").arg(id).arg(p.size()));
        refresh();
        clearImportForm();
        csvErrors->setPlainText(QString("Серия опубликована. RevisionId=%1, точек=%2. Хранение в СИ. Форма очищена.").arg(id).arg(p.size()));
        status("Серия опубликована. Форма очищена");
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
    calculationViews = new QStackedWidget;
    calculationViews->addWidget(root);
    auto* comparisonView = buildComparison();
    calculationViews->addWidget(comparisonView);
    tabs->addTab(calculationViews, "3. Расчёт и график");

    connect(compare, &QPushButton::clicked, this, [this, comparisonView] {
        const auto index = comparisonFirst->findData(seriesSelect->currentData().toInt());
        if (index >= 0) comparisonFirst->setCurrentIndex(index);
        if (comparisonSecond->count() > 1 && comparisonSecond->currentData() == comparisonFirst->currentData())
            comparisonSecond->setCurrentIndex(comparisonSecond->currentIndex() == 0 ? 1 : 0);
        calculationViews->setCurrentWidget(comparisonView);
    });
    connect(seriesSelect, &QComboBox::currentIndexChanged, this, [this](int) {
        int id = seriesSelect->currentData().toInt();
        if (!id) return;
        try {
            const auto points = store.points(id);
            if (points.empty()) return;
            rangeA->setValue(points.front().x);
            rangeB->setValue(points.back().x);
            const auto series = store.series();
            const auto selected =
                std::find_if(series.begin(), series.end(), [id](const SeriesCard& card) { return card.id == id; });
            if (selected == series.end()) return;
            clearCalculation();
            resultsTable->setHorizontalHeaderItem(0, new QTableWidgetItem(axisTitle(selected->kind)));
            plot->showData(points, {}, axisTitle(selected->kind), false, selected->kind == "LAYER_COUNT");
        } catch (...) {}
    });
    connect(run, &QPushButton::clicked, this, [this] { calculate(); });
    stop->setEnabled(false);
    connect(stop, &QPushButton::clicked, this, [this, stop] {
        modeling.cancel();
        stop->setEnabled(false);
        status("Отмена запрошена");
    });
    const auto enableControls = [this, run, stop](bool busy) {
        run->setEnabled(!busy);
        stop->setEnabled(busy);
        seriesSelect->setEnabled(!busy);
    };
    connect(&modeling, &ModelingService::started, this, [this, enableControls] {
        enableControls(true);
        progress->setValue(0);
        status("Расчёт");
    });
    connect(&modeling, &ModelingService::progressChanged, progress, &QProgressBar::setValue);
    connect(&modeling, &ModelingService::completed, this, [this, enableControls](const CalculationRun& result) {
        enableControls(false);
        finishCalculation(result);
    });
    connect(&modeling, &ModelingService::failed, this, [this, enableControls](const QString& message) {
        enableControls(false);
        error(message);
    });
    connect(&modeling, &ModelingService::cancelled, this, [this, enableControls] {
        enableControls(false);
        status("Расчёт отменён");
    });
    connect(save, &QPushButton::clicked, this, [this] { saveStudy(); });
    connect(exportData, &QPushButton::clicked, this, [this] { exportCsv(); });
    connect(exportPng, &QPushButton::clicked, this, [this] { exportPlot(plot); });
}

void Window::calculate() {
    if (modeling.isRunning()) return;
    clearCalculation();
    med::Request request;
    request.from = rangeA->value();
    request.to = rangeB->value();
    request.count = gridCount->value();
    request.single = singlePoint->isChecked();
    request.logarithmic = logGrid->isChecked();
    request.voltage = calcVoltage->isChecked();
    try {
        modeling.start(seriesSelect->currentData().toInt(), request);
    } catch (const std::exception& e) {
        error(e.what());
    }
}

void Window::clearCalculation() {
    lastSnapshot = {};
    lastResult = {};
    importedCsvMetadata = {};
    saveKey.clear();
    resultsTable->setRowCount(0);
    metricsLabel->setText("Максимум и добротность появятся после расчёта");
    metricsLabel->setToolTip({});
    progress->setValue(0);
    plot->showData({}, {}, "Аргумент", false);
}

void Window::finishCalculation(const CalculationRun& run) {
    const auto& result = run.result;
    QJsonArray points;
    for (size_t i = 0; i < result.points.size(); ++i) {
        const auto& point = result.points[i];
        const auto voltage = result.voltage.empty() ? QJsonValue(QJsonValue::Null) : QJsonValue(result.voltage[i]);
        points.append(QJsonArray{point.x, point.alpha, voltage});
    }
    lastSnapshot = run.snapshot;
    lastResult = {{"points", points},
                  {"maximum", result.maximum.alpha},
                  {"maximumX", result.maximum.x},
                  {"qDiagnostic", QString::fromStdString(result.qDiagnostic)}};
    if (result.q) lastResult["q"] = *result.q;
    if (!result.voltage.empty()) lastResult["warnings"] = QJsonArray{"Оценка по линейному предположению"};
    saveKey = QUuid::createUuid().toString(QUuid::WithoutBraces);
    showStoredResult(true);
}

void Window::showStoredResult(bool includeSource) {
    const auto kind = lastSnapshot.value("kind").toString();
    const auto rows = lastResult.value("points").toArray();
    const auto visibleCount = std::min<qsizetype>(500, rows.size());
    resultsTable->setRowCount(int(visibleCount));
    resultsTable->setHorizontalHeaderItem(0, new QTableWidgetItem(axisTitle(kind)));
    std::vector<med::Point> calculated, original;
    calculated.reserve(rows.size());
    for (qsizetype i = 0; i < rows.size(); ++i) {
        const auto row = rows[i].toArray();
        calculated.push_back({row[0].toDouble(), row[1].toDouble()});
        if (i < visibleCount) {
            for (int col = 0; col < 3; ++col) {
                const auto value = row.at(col);
                resultsTable->setItem(
                    int(i),
                    col,
                    new QTableWidgetItem(value.isDouble() ? QString::number(value.toDouble(), 'g', 12) : QString("—")));
            }
        }
    }
    if (includeSource) {
        for (const auto value : lastSnapshot.value("sourcePoints").toArray()) {
            const auto row = value.toArray();
            original.push_back({row[0].toDouble(), row[1].toDouble()});
        }
    }

    QStringList details;
    const auto maximum = lastResult.value("maximum");
    const auto maximumX = lastResult.value("maximumX");
    if (maximum.isDouble()) {
        auto text = QString("Максимум: αE=%1 В/А").arg(maximum.toDouble(), 0, 'g', 8);
        if (maximumX.isDouble()) text += QString(" при x=%1").arg(maximumX.toDouble(), 0, 'g', 8);
        details << text;
    }
    const auto q = lastResult.value("q");
    if (q.isDouble())
        details << QString("Q=%1").arg(q.toDouble(), 0, 'g', 8);
    else if (const auto diagnostic = lastResult.value("qDiagnostic").toString(); !diagnostic.isEmpty())
        details << diagnostic;
    if (const auto conditions = lastSnapshot.value("conditions").toString(); !conditions.isEmpty())
        details << conditions;
    for (const auto warning : lastResult.value("warnings").toArray()) {
        const auto message = warning.toString();
        if (!message.isEmpty() && !details.contains(message)) details << message;
    }
    metricsLabel->setText(details.join(". "));
    metricsLabel->setToolTip(QString::fromUtf8(QJsonDocument(lastSnapshot).toJson(QJsonDocument::Indented)));
    const bool logarithmic = lastSnapshot.value("request").toObject().value("log").toBool();
    plot->showData(std::move(original), std::move(calculated), axisTitle(kind), logarithmic, kind == "LAYER_COUNT");
    const auto total = QString("Готово: %1 точек").arg(rows.size());
    status(rows.size() > visibleCount ? total + " (в таблице первые 500)" : total);
}

void Window::saveStudy() {
    if (lastResult.isEmpty()) {
        error("Сначала выполните расчёт");
        return;
    }
    if (saveKey.isEmpty()) {
        error("Для записи нового исследования выполните расчёт");
        return;
    }
    bool ok = false;
    QString name =
        QInputDialog::getText(this, "Сохранение исследования", "Название", QLineEdit::Normal, "Исследование", &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    try {
        if (store.studyNameExists(name.trimmed())
            && QMessageBox::question(this,
                                     "Исследование уже существует",
                                     QString("Исследование «%1» уже сохранено.\n"
                                             "Сохранить ещё одно с тем же названием?")
                                         .arg(name),
                                     QMessageBox::Yes | QMessageBox::No)
                   != QMessageBox::Yes)
            return;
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
    const auto file = QFileDialog::getSaveFileName(this, "Экспорт расчёта", {}, "CSV (*.csv)");
    if (file.isEmpty()) return;
    auto metadata = importedCsvMetadata;
    auto metrics = lastResult;
    const auto points = metrics.take("points").toArray();
    const auto warnings = metrics.take("warnings").toArray();
    metadata["origin"] = "calculated";
    metadata["snapshot"] = lastSnapshot;
    metadata["resultMetrics"] = metrics;
    if (!warnings.isEmpty() || !metadata.contains("warnings")) metadata["warnings"] = warnings;
    try {
        writeCalculationCsv(file, {metadata, points});
        status("CSV экспортирован");
    } catch (const std::exception& e) {
        error(QString::fromUtf8(e.what()));
    }
}

QWidget* Window::buildComparison() {
    auto* page = new QWidget;
    auto* layout = new QHBoxLayout(page);
    auto* controls = new QWidget;
    controls->setFixedWidth(315);
    auto* form = new QFormLayout(controls);
    form->setContentsMargins(0, 0, 0, 0);
    form->setRowWrapPolicy(QFormLayout::WrapAllRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setFormAlignment(Qt::AlignTop);
    comparisonFirst = new QComboBox;
    comparisonSecond = new QComboBox;
    auto* back = new QPushButton("К расчёту");
    auto* compare = new QPushButton("Сравнить");
    comparisonLog = new QCheckBox("Логарифмическая шкала X");
    comparisonCsv = new QPushButton("Экспорт сравнения в CSV");
    comparisonPng = new QPushButton("Экспорт графика в PNG");
    form->addRow(back);
    form->addRow("Первая серия", comparisonFirst);
    form->addRow("Вторая серия", comparisonSecond);
    form->addRow(compare);
    form->addRow(comparisonLog);
    form->addRow(comparisonCsv);
    form->addRow(comparisonPng);
    layout->addWidget(controls, 0, Qt::AlignTop);

    comparisonPlot = new Plot;
    comparisonInfo = new QLabel;
    comparisonInfo->setTextFormat(Qt::PlainText);
    comparisonInfo->setWordWrap(true);
    auto* result = new QWidget;
    auto* resultLayout = new QVBoxLayout(result);
    resultLayout->setContentsMargins(0, 0, 0, 0);
    comparisonInfo->setMinimumHeight(comparisonInfo->fontMetrics().lineSpacing());
    resultLayout->addWidget(comparisonInfo);
    resultLayout->addWidget(comparisonPlot, 1);

    comparisonMessage = new QLabel;
    comparisonMessage->setTextFormat(Qt::PlainText);
    comparisonMessage->setAlignment(Qt::AlignCenter);
    comparisonMessage->setWordWrap(true);
    comparisonMessage->setMargin(16);
    comparisonMessage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);

    comparisonOutput = new QStackedWidget;
    comparisonOutput->addWidget(result);
    comparisonOutput->addWidget(comparisonMessage);
    layout->addWidget(comparisonOutput, 1);
    clearComparison();
    connect(back, &QPushButton::clicked, this, [this] { calculationViews->setCurrentIndex(0); });

    connect(comparisonFirst, &QComboBox::currentIndexChanged, this, &Window::clearComparison);
    connect(comparisonSecond, &QComboBox::currentIndexChanged, this, &Window::clearComparison);
    connect(compare, &QPushButton::clicked, this, &Window::compareSeries);
    connect(comparisonLog, &QCheckBox::toggled, comparisonPlot, &Plot::setLogarithmicScale);
    connect(comparisonCsv, &QPushButton::clicked, this, &Window::exportComparisonCsv);
    connect(comparisonPng, &QPushButton::clicked, this, [this] { exportPlot(comparisonPlot); });
    return page;
}

void Window::clearComparison() {
    comparison.reset();
    comparisonCsv->setEnabled(false);
    comparisonPng->setEnabled(false);
    comparisonLog->setEnabled(false);
    comparisonPlot->showComparison({}, {}, {}, {}, "Аргумент", false);
    comparisonInfo->clear();
    showComparisonMessage("Выберите две серии и нажмите «Сравнить».", false);
}

void Window::showComparisonMessage(const QString& message, bool isError) {
    comparisonMessage->setStyleSheet(isError ? "background-color: #ffffff; color: #b00020; font-weight: bold;"
                                             : "background-color: #ffffff; color: #4b5563;");
    comparisonMessage->setText(message);
    comparisonOutput->setCurrentWidget(comparisonMessage);
}

void Window::compareSeries() {
    clearComparison();
    const auto firstId = comparisonFirst->currentData().toInt();
    const auto secondId = comparisonSecond->currentData().toInt();
    if (!firstId || !secondId || firstId == secondId) {
        showComparisonMessage("Выберите две разные опубликованные серии.", true);
        return;
    }

    try {
        const auto series = store.series();
        const auto first = std::find_if(series.begin(), series.end(), [firstId](const SeriesCard& card) {
            return card.id == firstId;
        });
        const auto second = std::find_if(series.begin(), series.end(), [secondId](const SeriesCard& card) {
            return card.id == secondId;
        });
        if (first == series.end() || second == series.end())
            throw std::runtime_error("Одна из выбранных серий больше не доступна");
        if (first->kind != second->kind)
            throw std::runtime_error("Виды зависимостей различаются. Выберите две серии одного типа");

        const auto kind = seriesKind(first->kind);
        const auto issue = comparisonIssue(*first, *second, kind);
        if (!issue.isEmpty()) {
            showComparisonMessage("Сравнение невозможно. " + issue, true);
            return;
        }

        const auto firstSource = store.points(firstId);
        const auto secondSource = store.points(secondId);
        if (firstSource.empty() || secondSource.empty())
            throw std::runtime_error("В одной из выбранных серий нет точек");

        auto result = med::compare(firstSource, secondSource, kind);
        std::vector<med::Point> firstPoints, secondPoints;
        firstPoints.reserve(result.points.size());
        secondPoints.reserve(result.points.size());
        for (const auto& point : result.points) {
            firstPoints.push_back({point.x, point.first});
            secondPoints.push_back({point.x, point.second});
        }

        const auto name = [](const SeriesCard& card) { return QString("#%1 · %2").arg(card.id).arg(card.title); };
        comparisonPlot->showComparison(std::move(firstPoints),
                                       std::move(secondPoints),
                                       name(*first),
                                       name(*second),
                                       axisTitle(first->kind),
                                       kind == med::Kind::LayerCount);
        const auto canUseLog = comparisonPlot->supportsLogarithmicScale();
        comparisonLog->setEnabled(canUseLog);
        if (!canUseLog) comparisonLog->setChecked(false);
        comparisonLog->setToolTip(canUseLog ? QString()
                                            : "Логарифмическая шкала доступна для положительных частот или полей");
        comparisonPlot->setLogarithmicScale(canUseLog && comparisonLog->isChecked());
        comparisonInfo->setText(
            QString("RMSE: %1 В/А    Максимальная абсолютная ошибка: %2 В/А    Сопоставлено точек: %3")
                .arg(result.errors.rmse, 0, 'g', 8)
                .arg(result.errors.maxAbsoluteError, 0, 'g', 8)
                .arg(result.points.size()));
        comparison = SeriesComparison{*first, *second, std::move(result)};
        comparisonOutput->setCurrentWidget(comparisonPlot->parentWidget());
        comparisonCsv->setEnabled(true);
        comparisonPng->setEnabled(true);
    } catch (const std::exception& e) {
        showComparisonMessage("Сравнение недоступно. " + QString::fromUtf8(e.what()), true);
    }
}

void Window::exportComparisonCsv() {
    if (!comparison) return;
    const auto file = QFileDialog::getSaveFileName(this, "Экспорт сравнения", {}, "CSV (*.csv)");
    if (file.isEmpty()) return;
    try {
        writeComparisonCsv(file, *comparison);
        status("Сравнение экспортировано в CSV");
    } catch (const std::exception& e) {
        error(e.what());
    }
}

void Window::exportPlot(Plot* chart) {
    if (!chart->hasData()) {
        error("Нет данных для сохранения графика");
        return;
    }
    const auto file = QFileDialog::getSaveFileName(this, "График PNG", {}, "PNG (*.png)");
    if (file.isEmpty()) return;
    try {
        chart->savePng(file);
        status("PNG сохранён");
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
    studyInfo->setPlaceholderText("Выберите исследование и нажмите «Открыть снимок и результат»");
    historyPlot = new Plot;
    historyPointsTable = new QTableWidget;
    historyPointsTable->setColumnCount(3);
    historyPointsTable->setHorizontalHeaderLabels({"x, СИ", "αE, В/А", "U, В"});
    historyPointsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    auto* buttons = new QHBoxLayout;
    auto* open = new QPushButton("Открыть снимок и результат");
    auto* openGraph = new QPushButton("Показать график");
    auto* backup = new QPushButton("Резервная копия");
    auto* restore = new QPushButton("Восстановить БД");
    buttons->addWidget(open);
    buttons->addWidget(openGraph);
    buttons->addWidget(backup);
    buttons->addWidget(restore);
    l->addWidget(historyTable);
    l->addLayout(buttons);
    auto* historyContent = new QSplitter(Qt::Vertical);
    historyContent->addWidget(historyPlot);
    historyContent->addWidget(historyPointsTable);
    historyContent->addWidget(studyInfo);
    historyContent->setStretchFactor(0, 3);
    historyContent->setStretchFactor(1, 3);
    historyContent->setStretchFactor(2, 2);
    historyTable->setMaximumHeight(160);
    l->addWidget(historyContent, 1);
    tabs->addTab(root, "4. История и копии");
    const auto openStudy = [this](bool chart) {
        const auto row = historyTable->currentRow();
        if (row < 0) return;
        const auto id = historyTable->item(row, 0)->text().toInt();
        try {
            for (const auto& study : store.studies()) {
                if (study.id != id) continue;
                const auto snapshot = QJsonDocument::fromJson(study.snapshot.toUtf8()).object();
                const auto result = QJsonDocument::fromJson(study.result.toUtf8()).object();
                if (!chart) {
                    const auto points = result.value("points").toArray();
                    std::vector<med::Point> original, calculated;
                    for (const auto& item : snapshot.value("sourcePoints").toArray()) {
                        const auto row = item.toArray();
                        if (row.size() >= 2) original.push_back({row[0].toDouble(), row[1].toDouble()});
                    }
                    const int visibleCount = int(std::min<qsizetype>(500, points.size()));
                    historyPointsTable->setRowCount(visibleCount);
                    for (qsizetype i = 0; i < points.size(); ++i) {
                        const auto row = points[i].toArray();
                        if (row.size() < 2) continue;
                        calculated.push_back({row[0].toDouble(), row[1].toDouble()});
                        if (i < visibleCount) {
                            for (int col = 0; col < 3; ++col) {
                                const auto value = row.at(col);
                                historyPointsTable->setItem(int(i), col,
                                    new QTableWidgetItem(value.isDouble()
                                        ? QString::number(value.toDouble(), 'g', 12) : QString("—")));
                            }
                        }
                    }
                    const auto kind = snapshot.value("kind").toString();
                    historyPointsTable->setHorizontalHeaderItem(0, new QTableWidgetItem(axisTitle(kind)));
                    const bool isLog = snapshot.value("request").toObject().value("log").toBool();
                    historyPlot->showData(std::move(original), std::move(calculated), axisTitle(kind), isLog,
                                          kind == "LAYER_COUNT");
                    const auto request = snapshot.value("request").toObject();
                    QStringList info;
                    info << "Исследование: " + study.name;
                    info << "Тип: " + kind;
                    info << "Источник: " + snapshot.value("source").toString();
                    info << "Условия: " + snapshot.value("conditions").toString();
                    info << QString("Ревизия серии: %1").arg(snapshot.value("revisionId").toInt());
                    info << QString("Точек в расчёте: %1").arg(points.size());
                    info << QString("Параметры расчёта: %1").arg(QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact)));
                    if (result.value("maximum").isDouble())
                        info << QString("Максимум αE: %1 В/А").arg(result.value("maximum").toDouble(), 0, 'g', 9);
                    if (result.value("q").isDouble())
                        info << QString("Добротность Q: %1").arg(result.value("q").toDouble(), 0, 'g', 9);
                    else if (!result.value("qDiagnostic").toString().isEmpty())
                        info << "Добротность: " + result.value("qDiagnostic").toString();
                    studyInfo->setPlainText(info.join("\n"));
                } else {
                    if (modeling.isRunning()) throw std::runtime_error("Дождитесь завершения текущего расчёта");
                    if (result.value("points").toArray().isEmpty()) throw std::runtime_error("Нет сохранённых точек");
                    clearCalculation();
                    lastSnapshot = snapshot;
                    lastResult = result;
                    showStoredResult(true);
                    metricsLabel->setText("Из истории: " + study.name + ". " + metricsLabel->text());
                    calculationViews->setCurrentIndex(0);
                    tabs->setCurrentWidget(calculationViews);
                }
                break;
            }
        } catch (const std::exception& e) {
            error(QString::fromUtf8(e.what()));
        }
    };
    connect(open, &QPushButton::clicked, this, [openStudy] { openStudy(false); });
    connect(openGraph, &QPushButton::clicked, this, [openStudy] { openStudy(true); });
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
        if (modeling.isRunning()) {
            error("Дождитесь завершения или отмените текущий расчёт");
            return;
        }
        if (QMessageBox::question(this, "Подтверждение", "Заменить рабочую БД резервной копией?") != QMessageBox::Yes)
            return;
        QString p = QFileDialog::getOpenFileName(this, "Выберите копию", {}, "SQLite (*.sqlite);;Все файлы (*)");
        if (p.isEmpty()) return;
        try {
            store.restore(p);
            clearCalculation();
            clearComparison();
            clearImportForm();
            csvErrors->clear();
            studyInfo->clear();
            historyPointsTable->setRowCount(0);
            historyPointsTable->setHorizontalHeaderItem(0, new QTableWidgetItem("x, СИ"));
            historyPlot->showData({}, {}, "Аргумент", false);
            refresh(true);
            status("БД восстановлена. Страховочная копия: *.pre_restore");
        } catch (const std::exception& e) {
            error(e.what());
        }
    });
}

void Window::refresh(bool resetRanges) {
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
    const auto materials = store.materials();
    refill(materialCard, materials);
    refill(materialSelect, materials);
    refill(sampleSelect, store.samples());
    refill(importSample, store.samples());
    const auto series = store.series();
    const auto refillSeries = [&series](QComboBox* combo, int fallback) {
        const QSignalBlocker blocker(combo);
        const auto previous = combo->currentData().toInt();
        combo->clear();
        for (const auto& card : series)
            combo->addItem(QString("#%1 · %2 · %3").arg(card.id).arg(card.title).arg(card.kind), card.id);
        const auto index = combo->findData(previous);
        if (index >= 0)
            combo->setCurrentIndex(index);
        else if (fallback < combo->count())
            combo->setCurrentIndex(fallback);
        return previous != combo->currentData().toInt();
    };
    if ((refillSeries(seriesSelect, 0) || resetRanges) && seriesSelect->count()) {
        const auto points = store.points(seriesSelect->currentData().toInt());
        if (!points.empty()) {
            rangeA->setValue(points.front().x);
            rangeB->setValue(points.back().x);
        }
    }
    const auto firstChanged = refillSeries(comparisonFirst, 0);
    const auto secondChanged = refillSeries(comparisonSecond, 1);
    if (firstChanged || secondChanged) clearComparison();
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
