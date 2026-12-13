#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "config.h"
#include "recentlist.h"
#include "viewer.h"

#include <QByteArray>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QLabel>
#include <QMainWindow>
#include <QScopedPointer>
#include <QTimer>
#include <QTranslator>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class QFile;

class MainWindow : public QMainWindow, public RecentList::IRecentFileSignalReceiver
{
    Q_OBJECT

public:
    using FileValidator = QString (*)(const QFile & file);

    explicit MainWindow(const Config & config, QWidget *parent = nullptr);
    ~MainWindow();

    void init();
    bool openFileForTesting(const QString & filename);
    bool openFileForTesting(const QString & filename, FileValidator validator);

    void onActionRecentFile(int index, const QString & filename) override;

protected:
    void dragEnterEvent(QDragEnterEvent * event) override;
    void dropEvent(QDropEvent * event) override;
    bool eventFilter(QObject * watched, QEvent * event) override;
    void changeEvent(QEvent * event) override;
    void closeEvent(QCloseEvent * event) override;

private slots:
    void on_actionExit_triggered();

    void on_actionOpen_triggered();
    void on_actionRemoveRecentFile_triggered();
    void on_actionClearRecentFiles_triggered();
    void on_menu_Encoding_triggered(QAction * action);

    void on_actionClose_triggered();
    void on_actionFind_triggered();
    void on_actionFindNext_triggered();
    void on_actionFindPrevious_triggered();

    void on_actionReload_triggered();
    void on_actionFont_triggered();

    void on_actionZoomIn_triggered();

    void on_actionZoomOut_triggered();

    void on_actionRestoreDefaultZoom_triggered();

    void on_actionAbout_triggered();

    void on_actionLineHeight_triggered();
    void on_actionWordWrap_triggered(bool enabled);

    void onActionLanguageTriggered();

    void onAutoScrollingChanged(bool onOff, Viewer::Direction dir);

private:
    QScopedPointer<Ui::MainWindow> ui;
    QScopedPointer<QTranslator> translator_;

    QLabel * statusBarLabels_[4] = {};
    QLabel * encodingStatusLabel_ = nullptr;

    QString fileName_;
    QByteArray fileEncoding_;
    QString effectiveEncoding_;
    QString searchText_;
    int fileSize_ = 0;
    bool openDialogShown_ = false;
    QFileSystemWatcher fileWatcher_;
    QTimer fileWatchTimer_;
    QDateTime observedFileModified_;
    qint64 observedFileSize_ = -1;
    bool fileChangePending_ = false;

    bool autoScrolling_ = false;
    Viewer::Direction autoScrollDirection_ = Viewer::Direction::None;

    Config config_;
    QScopedPointer<RecentList> recentList_;

    void initWindowState();
    void addDocumentJumpShortcut(const QKeySequence & shortcut, void (MainWindow::*jump)());
    void jumpToDocumentStart();
    void jumpToDocumentEnd();
    void initStatusBar();
    void initTextBrowser();
    void initRecentFilesMenu();
    void updateRecentFileActions();
    void initEncodingMenu();
    void updateEncodingMenu();
    void findText(QTextDocument::FindFlags flags, bool prompt = false);
    void initLanguageMenu();
    void setLanguage(Config::Language language);
    void initThemeMenu();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    void onActionThemeTriggered(QAction * action);
#endif

    void changeLanguage(const QStringList & localeList);
    void resetLanguage();

    void recordCurrentDocument();
    void saveRecentFiles();
    bool openFile(const QString & filename);
    bool openFile(const QString & filename, FileValidator validator,
                  const QByteArray & encoding = QByteArray(), bool showWaitCursor = false);
    static QString validateFile(const QFile & file);
    void stopFileWatch();
    void resetFileWatch(qint64 size = -1, const QDateTime & modified = {});
    void checkWatchedFile();
    void dismissFileChange();
    void updateFileChangeBarStyle();

    void refreshStatusBar();
    void refreshStatusBarReadingProgress();
    void refreshStatusBarAutoScrollState();

    bool isFileOpened() const { return !fileName_.isEmpty(); }
};
#endif // MAINWINDOW_H
