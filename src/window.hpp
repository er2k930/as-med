#pragma once

#include "storage.hpp"
#include <QMainWindow>
#include <QJsonObject>
#include <QThread>
#include <atomic>

class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QLineEdit;
class QCheckBox;
class QTableWidget;
class QPlainTextEdit;
class QLabel;
class QProgressBar;
class QTabWidget;
class QPushButton;

class Plot : public QWidget {
    std::vector<med::Point> original, calculated;
    QString axis = "f, Гц";
    bool logAxis = false;

public:
    explicit Plot(QWidget* parent = nullptr);
    void showData(std::vector<med::Point> src, std::vector<med::Point> calc, const QString& x, bool logarithmic);
    void savePng(const QString& path);

protected:
    void paintEvent(QPaintEvent*) override;
};

class Window : public QMainWindow {
    Storage store;
    QTabWidget* tabs = nullptr;
    QLineEdit *materialName = nullptr, *materialProperty = nullptr, *materialUnit = nullptr, *materialSource = nullptr,
              *sampleName = nullptr, *sampleClamp = nullptr;
    QDoubleSpinBox *materialValue = nullptr, *sampleLength = nullptr, *sampleWidth = nullptr, *layerThickness = nullptr;
    QComboBox *materialSelect = nullptr, *sampleSelect = nullptr, *importSample = nullptr, *kind = nullptr,
              *xUnit = nullptr, *alphaUnit = nullptr, *origin = nullptr, *signal = nullptr, *seriesSelect = nullptr;
    QLineEdit *seriesTitle = nullptr, *seriesSource = nullptr, *seriesConditions = nullptr, *historyName = nullptr;
    QDoubleSpinBox *thickness = nullptr, *acField = nullptr, *rangeA = nullptr, *rangeB = nullptr;
    QSpinBox* gridCount = nullptr;
    QCheckBox *fieldKnown = nullptr, *logGrid = nullptr, *singlePoint = nullptr, *calcVoltage = nullptr;
    QTableWidget *csvTable = nullptr, *resultsTable = nullptr, *historyTable = nullptr;
    QPlainTextEdit *csvErrors = nullptr, *studyInfo = nullptr;
    QLabel *state = nullptr, *metricsLabel = nullptr;
    QProgressBar* progress = nullptr;
    Plot* plot = nullptr;
    QString importedFile;
    std::vector<med::Point> stagedPoints, runPoints, runSource;
    SeriesCard runSeries;
    med::Result runResult;
    QJsonObject lastSnapshot, lastResult;
    QString saveKey;
    QVector<QPair<int, double>> layers;
    std::atomic_bool cancel{false};
    QThread* calcThread = nullptr;
    
    void buildCatalog();
    void buildImport();
    void buildCalculate();
    void buildHistory();
    void refresh();
    void chooseCsv();
    void importCsv();
    void calculate();
    void finishCalculation(med::Result result);
    void saveStudy();
    void exportCsv();
    void compareSeries();
    void error(const QString& what);
    void status(const QString& what);
    QString axisTitle(const QString& k) const;

public:
    explicit Window(const QString& dbPath, QWidget* parent = nullptr);
    ~Window() override;
};
