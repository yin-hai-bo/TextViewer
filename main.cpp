#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QApplication::setOrganizationName("yinhaibo");
    QApplication::setApplicationName("text-viewer");
    const QString roaming = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString local = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (roaming.isEmpty() || local.isEmpty()) {
        QMessageBox::critical(nullptr, QString(),
                              QApplication::translate("main", "Could not locate the settings directories."));
        return 1;
    }

    const Config config(QDir(roaming).filePath("preferences.json"), QDir(local).filePath("state.json"));
    MainWindow w(config);
    w.init();
    w.show();
    return a.exec();
}
