#pragma once

#include "modeling_service.hpp"
#include "series_comparison.hpp"
#include <QMainWindow>
#include <QJsonObject>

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
class QStackedWidget;
class QPushButton;
class Plot;

class Window : public QMainWindow {
    Storage store;
    ModelingService modeling;
    QTabWidget* tabs = nullptr;
    QStackedWidget* calculationViews = nullptr;
    QLineEdit *materialName = nullptr, *materialProperty = nullptr, *materialUnit = nullptr, *materialSource = nullptr,
              *sampleName = nullptr, *sampleClamp = nullptr;
    QDoubleSpinBox *materialValue = nullptr, *sampleLength = nullptr, *sampleWidth = nullptr, *layerThickness = nullptr;
    QComboBox *materialCard = nullptr, *materialSelect = nullptr, *sampleSelect = nullptr, *importSample = nullptr,
              *kind = nullptr, *xUnit = nullptr, *alphaUnit = nullptr, *origin = nullptr, *signal = nullptr,
              *seriesSelect = nullptr;
    QLineEdit *seriesTitle = nullptr, *seriesSource = nullptr, *seriesConditions = nullptr, *historyName = nullptr;
    QDoubleSpinBox *thickness = nullptr, *acField = nullptr, *rangeA = nullptr, *rangeB = nullptr;
    QSpinBox* gridCount = nullptr;
    QCheckBox *fieldKnown = nullptr, *logGrid = nullptr, *singlePoint = nullptr, *calcVoltage = nullptr;
    QTableWidget *csvTable = nullptr, *resultsTable = nullptr, *historyTable = nullptr, *historyPointsTable = nullptr;
    QPlainTextEdit *csvErrors = nullptr, *studyInfo = nullptr;
    QLabel *state = nullptr, *metricsLabel = nullptr;
    QProgressBar* progress = nullptr;
    Plot* plot = nullptr;
    Plot* historyPlot = nullptr;
    QComboBox *comparisonFirst = nullptr, *comparisonSecond = nullptr;
    Plot* comparisonPlot = nullptr;
    QLabel* comparisonInfo = nullptr;
    QLabel* comparisonMessage = nullptr;
    QStackedWidget* comparisonOutput = nullptr;
    QCheckBox* comparisonLog = nullptr;
    QPushButton *comparisonCsv = nullptr, *comparisonPng = nullptr;
    std::optional<SeriesComparison> comparison;
    QJsonObject lastSnapshot, lastResult, importedCsvMetadata;
    QString saveKey;
    QVector<QPair<int, double>> layers;
    void buildCatalog();
    void buildImport();
    void buildCalculate();
    void buildHistory();
    QWidget* buildComparison();
    void refresh(bool resetRanges = false);
    void chooseCsv();
    void openCalculationCsv(const QString& contents);
    void importCsv();
    void clearImportForm();
    void refreshLayers();
    void calculate();
    void finishCalculation(const CalculationRun& run);
    void clearCalculation();
    void showStoredResult(bool includeSource);
    void saveStudy();
    void exportCsv();
    void compareSeries();
    void clearComparison();
    void showComparisonMessage(const QString& message, bool isError);
    void exportComparisonCsv();
    void exportPlot(Plot* chart);
    void error(const QString& what);
    void status(const QString& what);
    QString axisTitle(const QString& k) const;

public:
    explicit Window(const QString& dbPath, QWidget* parent = nullptr);
};
