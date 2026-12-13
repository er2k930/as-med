#include "window.hpp"
#include <QApplication>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("АС МЭД — прототип");
    app.setOrganizationName("AS_MED");
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    try {
        Window window(dir + "/as_med.sqlite");
        window.show();
        return app.exec();
    } catch (const std::exception& e) {
        QMessageBox::critical(nullptr, "Ошибка запуска", QString::fromUtf8(e.what()));
        return 1;
    }
}
