#include "config.h"
#include "mainwindow.h"
#include "viewer.h"

#include <QAction>
#include <QDir>
#include <QDragEnterEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPalette>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>
#include <QUuid>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace
{
bool hasCloseOnlyTitleBar(QInputDialog & dialog)
{
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        const auto handle = reinterpret_cast<HWND>(dialog.winId());
        const auto style = GetWindowLongPtr(handle, GWL_STYLE);
        return (style & WS_SYSMENU) && !(style & (WS_MINIMIZEBOX | WS_MAXIMIZEBOX));
    }
#endif
    const auto flags = dialog.windowFlags();
    return flags.testFlag(Qt::WindowCloseButtonHint) && !(flags & Qt::WindowMinMaxButtonsHint);
}

QTemporaryDir & settingsRoot()
{
    static QTemporaryDir DIR;
    return DIR;
}

QString uniqueName(const char * suffix)
{
    return QString("TextViewerMainWindowTests_%1_%2")
        .arg(suffix)
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
}

Config testConfig(const QString & application)
{
    const QDir directory(settingsRoot().filePath(application));
    return Config(directory.filePath("roaming/preferences.json"),
                  directory.filePath("local/state.json"));
}

QStringList recentPaths(const Config & config)
{
    QStringList paths;
    for (const auto & document : config.recentDocuments()) {
        paths.append(document.path);
    }
    return paths;
}

QString createTestFile(const char * suffix, const QString & content)
{
    QString const path = QDir(QDir::currentPath())
                             .filePath("main_window_test_files/" + uniqueName(suffix) + ".txt");
    QDir().mkpath(QFileInfo(path).absolutePath());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "Failed to create test file" << path << file.errorString();
        return QString();
    }

    if (file.write(content.toUtf8()) < 0 || !file.flush()) {
        qWarning() << "Failed to write test file" << path << file.errorString();
        return QString();
    }

    return path;
}

QString createTestFilePath(const char * suffix)
{
    QString const path = QDir(QDir::currentPath())
                             .filePath("main_window_test_files/" + uniqueName(suffix) + ".txt");
    QDir().mkpath(QFileInfo(path).absolutePath());
    return path;
}

QList<QAction *> recentFileActions(QMenu & menu)
{
    QList<QAction *> actions;
    for (QAction * action : menu.actions()) {
        if (action != nullptr && action->text().contains(" - ")) {
            actions.push_back(action);
        }
    }
    return actions;
}

QString statusBarDocumentText(const MainWindow & window)
{
    auto * statusBar = window.findChild<QStatusBar *>("statusbar");
    if (statusBar == nullptr) {
        return QString();
    }

    for (QLabel * label : statusBar->findChildren<QLabel *>()) {
        QString const text = label->text();
        if (text == QString("(No document)") || text.startsWith("Text size: ")) {
            return text;
        }
    }

    return QString();
}

QString openFileAndCaptureWarning(MainWindow & window, const QString & path)
{
    QString warningText;

    QTimer::singleShot(0, [&warningText]() {
        auto * widget = QApplication::activeModalWidget();
        auto * messageBox = qobject_cast<QMessageBox *>(widget);
        QVERIFY(messageBox != nullptr);
        warningText = messageBox->text();
        messageBox->accept();
    });

    bool const opened = window.openFileForTesting(path);
    if (opened) {
        qWarning() << "Expected open failure for" << path;
    }
    if (!opened) {
        return warningText;
    }
    return warningText;
}

QString openFileAndCaptureWarning(
    MainWindow & window,
    const QString & path,
    MainWindow::FileValidator validator)
{
    QString warningText;

    QTimer::singleShot(0, [&warningText]() {
        auto * widget = QApplication::activeModalWidget();
        auto * messageBox = qobject_cast<QMessageBox *>(widget);
        QVERIFY(messageBox != nullptr);
        warningText = messageBox->text();
        messageBox->accept();
    });

    bool const opened = window.openFileForTesting(path, validator);
    if (opened) {
        qWarning() << "Expected open failure for" << path;
    }
    if (!opened) {
        return warningText;
    }
    return warningText;
}

QString rejectAsTooLarge(const QFile &)
{
    return QString("Too large file.");
}
}

class MainWindowTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init_startsWithClosedDocumentState();
    void init_selectsSystemLanguageByDefault();
    void themeMenu_remembersSelection();
    void wordWrapMenu_updatesViewerAndRemembersSelection();
    void encodingMenu_reloadsText_data();
    void encodingMenu_reloadsText();
    void encodingMenu_preservesDocumentOnInvalidInput();
    void openDialog_startsInDocuments();
    void reloadShortcut_readsCurrentFileWithSelectedEncoding();
    void fileWatcher_promptsWithoutReloading();
    void openFile_loadsNormalTextAndUpdatesWindowState();
    void openFile_rejectsEmptyFile();
    void openFile_rejectsMissingFile();
    void openFile_usesInjectedValidator();
    void closingFiles_updatesRecentMenuAndDeduplicates();
    void recentMenuAction_promotesEntryOnlyAfterClose();
    void recentFiles_canRemoveAndClearHistory();
    void failedRecentOpen_preservesHistoryAndDocument();
    void readingPosition_restoresAcrossWordWrap_data();
    void readingPosition_restoresAcrossWordWrap();
    void exiting_persistsGeometryAndCurrentDocument_data();
    void exiting_persistsGeometryAndCurrentDocument();
    void shortcut_stopsAutoScrollBeforeTriggeringAction();
    void fileMenuShortcut_stopsAutoScrollWhenMenuOpens();
    void dropLocalFile_opensDocument();
    void documentJumpShortcuts_reachBothEnds();
    void searchShortcuts_findInBothDirections();
};

void MainWindowTest::searchShortcuts_findInBothDirections()
{
    const QString path = createTestFile("search", "alpha beta ALPHA");
    QVERIFY(!path.isEmpty());

    MainWindow window(testConfig(uniqueName("search")));
    window.init();
    auto * menu = window.findChild<QMenu *>("menu_Search");
    QVERIFY(menu != nullptr);
    QVERIFY(window.menuBar()->actions().contains(menu->menuAction()));
    QCOMPARE(menu->actions().size(), 3);
    QVERIFY(!menu->isEnabled());

    QVERIFY(window.openFileForTesting(path));
    QVERIFY(menu->isEnabled());
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    QVERIFY(viewer != nullptr);

    auto * encodingMenu = window.findChild<QMenu *>("menu_Encoding");
    QVERIFY(encodingMenu != nullptr);
    QTest::keyClick(viewer, Qt::Key_S, Qt::AltModifier);
    QTRY_VERIFY(menu->isVisible());
    QTest::keyClick(menu, Qt::Key_Escape);
    QTest::keyClick(viewer, Qt::Key_E, Qt::AltModifier);
    QTRY_VERIFY(encodingMenu->isVisible());
    QTest::keyClick(encodingMenu, Qt::Key_Escape);

    bool closeOnlyTitleBar = false;
    QTimer::singleShot(0, [&closeOnlyTitleBar] {
        auto * dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
        if (dialog != nullptr) {
            closeOnlyTitleBar = hasCloseOnlyTitleBar(*dialog);
            dialog->setTextValue("alpha");
            dialog->accept();
            QCOMPARE(dialog->layout()->contentsMargins(), QMargins(20, 20, 20, 20));
            QCOMPARE(dialog->layout()->spacing(), 12);
        }
    });
    QTest::keyClick(viewer, Qt::Key_F, Qt::ControlModifier);
    QVERIFY(closeOnlyTitleBar);
    QCOMPARE(viewer->textCursor().selectedText(), QString("alpha"));

    QTest::keyClick(viewer, Qt::Key_F3);
    QCOMPARE(viewer->textCursor().selectedText(), QString("ALPHA"));
    QTest::keyClick(viewer, Qt::Key_F3);
    QCOMPARE(viewer->textCursor().selectedText(), QString("alpha"));
    QTest::keyClick(viewer, Qt::Key_F3, Qt::ShiftModifier);
    QCOMPARE(viewer->textCursor().selectedText(), QString("ALPHA"));
    QTest::keyClick(viewer, Qt::Key_F3, Qt::ShiftModifier);
    QCOMPARE(viewer->textCursor().selectedText(), QString("alpha"));
}

void MainWindowTest::shortcut_stopsAutoScrollBeforeTriggeringAction()
{
    QString const path = createTestFile("shortcut", "hello\nworld");
    QVERIFY(!path.isEmpty());

    MainWindow window(testConfig(uniqueName("shortcut")));
    window.init();
    QVERIFY(window.openFileForTesting(path));
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));

    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * zoomAction = window.findChild<QAction *>("actionZoomIn");
    QVERIFY(viewer != nullptr);
    QVERIFY(zoomAction != nullptr);

    QTest::mouseClick(viewer->viewport(), Qt::MiddleButton, Qt::NoModifier,
                      viewer->viewport()->rect().center());
    QVERIFY(viewer->isAutoScrollState());

    bool scrollingWhenTriggered = true;
    connect(zoomAction, &QAction::triggered, viewer, [&] {
        scrollingWhenTriggered = viewer->isAutoScrollState();
    });
    QSignalSpy triggered(zoomAction, &QAction::triggered);
    QTest::keyClick(viewer, Qt::Key_Equal, Qt::ControlModifier);

    QCOMPARE(triggered.count(), 1);
    QVERIFY(!scrollingWhenTriggered);
    QVERIFY(!viewer->isAutoScrollState());
}

void MainWindowTest::fileMenuShortcut_stopsAutoScrollWhenMenuOpens()
{
    QString const path = createTestFile("file_menu", "hello\nworld");
    QVERIFY(!path.isEmpty());

    QString const application = uniqueName("file_menu");
    testConfig(application).setLanguage(Config::Language::English);
    MainWindow window(testConfig(application));
    window.init();
    QVERIFY(window.openFileForTesting(path));
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));

    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * fileMenu = window.findChild<QMenu *>("menu_File");
    QVERIFY(viewer != nullptr);
    QVERIFY(fileMenu != nullptr);

    QTest::mouseClick(viewer->viewport(), Qt::MiddleButton, Qt::NoModifier,
                      viewer->viewport()->rect().center());
    QVERIFY(viewer->isAutoScrollState());

    QTest::keyClick(viewer, Qt::Key_F, Qt::AltModifier);

    QTRY_VERIFY(fileMenu->isVisible());
    QVERIFY(!viewer->isAutoScrollState());
    fileMenu->close();
}

void MainWindowTest::dropLocalFile_opensDocument()
{
    QString const path = createTestFile("drop", "dropped text");
    QVERIFY(!path.isEmpty());

    MainWindow window(testConfig(uniqueName("drop")));
    window.init();
    QVERIFY(window.acceptDrops());
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    QVERIFY(viewer != nullptr);
    QVERIFY(!viewer->viewport()->acceptDrops());

    QMimeData data;
    data.setUrls({QUrl::fromLocalFile(path)});
    QPoint const pos = window.rect().center();
    QDragEnterEvent enter(pos, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &enter);
    QVERIFY(enter.isAccepted());

    QDropEvent drop(pos, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &drop);
    QVERIFY(drop.isAccepted());
    QCOMPARE(viewer->toPlainText(), QString("dropped text"));
}

void MainWindowTest::documentJumpShortcuts_reachBothEnds()
{
    QString const path = createTestFile("document_jump", QString("line\n").repeated(2000));
    QVERIFY(!path.isEmpty());

    MainWindow window(testConfig(uniqueName("document_jump")));
    window.init();
    QVERIFY(window.openFileForTesting(path));
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));

    auto * viewer = window.findChild<Viewer *>("textBrowser");
    QVERIFY(viewer != nullptr);
    auto * bar = viewer->verticalScrollBar();
    auto * progress = window.findChild<QLabel *>("readingProgressStatusLabel");
    QVERIFY(progress != nullptr);
    const int range = bar->maximum() - bar->minimum();
    QVERIFY(range >= 100);
    QCOMPARE(progress->text(), QString("0%"));
    bar->setValue(bar->minimum() + (range + 1) / 2);
    QCOMPARE(progress->text(), QString("50%"));

    QTest::mouseClick(viewer->viewport(), Qt::MiddleButton, Qt::NoModifier,
                      viewer->viewport()->rect().center());
    QVERIFY(viewer->isAutoScrollState());

    QTest::keyClick(viewer, Qt::Key_End, Qt::ControlModifier);
    QCOMPARE(bar->value(), bar->maximum());
    QCOMPARE(progress->text(), QString("100%"));
    QVERIFY(!viewer->isAutoScrollState());

    QTest::keyClick(viewer, Qt::Key_Home, Qt::ControlModifier);
    QCOMPARE(bar->value(), bar->minimum());
    QCOMPARE(progress->text(), QString("0%"));

    auto * closeAction = window.findChild<QAction *>("actionClose");
    QVERIFY(closeAction != nullptr);
    closeAction->trigger();
    QVERIFY(progress->text().isEmpty());
}

void MainWindowTest::initTestCase()
{
    QVERIFY(settingsRoot().isValid());
}

void MainWindowTest::init_startsWithClosedDocumentState()
{
    MainWindow window(testConfig(uniqueName("empty_state")));
    window.init();
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto * closeAction = window.findChild<QAction *>("actionClose");
    auto * openAction = window.findChild<QAction *>("actionOpen");
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * statusBar = window.findChild<QStatusBar *>("statusbar");

    QVERIFY(closeAction != nullptr);
    QVERIFY(openAction != nullptr);
    QVERIFY(viewer != nullptr);
    QVERIFY(statusBar != nullptr);

    QCOMPARE(window.windowTitle(), QString("Text Viewer"));
    QVERIFY(openAction->isEnabled());
    QVERIFY(!closeAction->isEnabled());
    QVERIFY(viewer->toPlainText().isEmpty());

    bool foundEmptyState = false;
    for (QLabel * label : statusBar->findChildren<QLabel *>()) {
        if (label->text() == QString("(No document)")) {
            foundEmptyState = true;
            break;
        }
    }
    QVERIFY(foundEmptyState);
}

void MainWindowTest::themeMenu_remembersSelection()
{
    const QString application = uniqueName("theme");
    MainWindow window(testConfig(application));
    window.init();

    auto * menu = window.findChild<QMenu *>("menu_Theme");
    QVERIFY(menu != nullptr);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QVERIFY(menu->menuAction()->isVisible());
    auto * system = window.findChild<QAction *>("actionThemeSystem");
    auto * light = window.findChild<QAction *>("actionThemeLight");
    auto * dark = window.findChild<QAction *>("actionThemeDark");
    QVERIFY(system && light && dark);
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * fileChangeBar = window.findChild<QWidget *>("fileChangeBar");
    QVERIFY(viewer && fileChangeBar);
    QVERIFY(system->isChecked());
    const auto systemScheme = QApplication::styleHints()->colorScheme();
    const bool nativeWindows = QApplication::platformName() == "windows";

    dark->trigger();
    QVERIFY(dark->isChecked());
    QVERIFY(!system->isChecked());
    QCOMPARE(testConfig(application).theme(), Config::Theme::Dark);
    if (nativeWindows) {
        QTRY_COMPARE(QApplication::styleHints()->colorScheme(), Qt::ColorScheme::Dark);
        QTRY_VERIFY(viewer->palette().color(QPalette::Base).lightness()
                    < viewer->palette().color(QPalette::Text).lightness());
        QTRY_VERIFY(fileChangeBar->styleSheet().contains("#243D40"));
    }

    {
        MainWindow reopened(testConfig(application));
        reopened.init();
        auto * restored = reopened.findChild<QAction *>("actionThemeDark");
        QVERIFY(restored && restored->isChecked());
    }

    light->trigger();
    QVERIFY(light->isChecked());
    QVERIFY(!dark->isChecked());
    QCOMPARE(testConfig(application).theme(), Config::Theme::Light);
    if (nativeWindows) {
        QTRY_COMPARE(QApplication::styleHints()->colorScheme(), Qt::ColorScheme::Light);
        QTRY_VERIFY(viewer->palette().color(QPalette::Base).lightness()
                    > viewer->palette().color(QPalette::Text).lightness());
        QTRY_VERIFY(fileChangeBar->styleSheet().contains("#E6EFF8"));
    }

    system->trigger();
    QVERIFY(system->isChecked());
    QVERIFY(!light->isChecked());
    QCOMPARE(testConfig(application).theme(), Config::Theme::System);
    if (nativeWindows) {
        QTRY_COMPARE(QApplication::styleHints()->colorScheme(), systemScheme);
    }
#else
    QVERIFY(!menu->menuAction()->isVisible());
#endif
}

void MainWindowTest::wordWrapMenu_updatesViewerAndRemembersSelection()
{
    const QString application = uniqueName("word_wrap");
    const QString path = createTestFile("word_wrap", QString(2000, 'x'));
    QVERIFY(!path.isEmpty());

    MainWindow window(testConfig(application));
    window.init();
    window.show();
    QVERIFY(window.openFileForTesting(path));

    auto * action = window.findChild<QAction *>("actionWordWrap");
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    QVERIFY(action && viewer);
    QVERIFY(action->isChecked());
    QCOMPARE(viewer->lineWrapMode(), QTextEdit::WidgetWidth);
    QTRY_COMPARE(viewer->horizontalScrollBar()->maximum(), 0);

    action->trigger();
    QVERIFY(!action->isChecked());
    QCOMPARE(viewer->lineWrapMode(), QTextEdit::NoWrap);
    QTRY_VERIFY(viewer->horizontalScrollBar()->maximum() > 0);

    MainWindow reopened(testConfig(application));
    reopened.init();
    auto * restoredAction = reopened.findChild<QAction *>("actionWordWrap");
    auto * restoredViewer = reopened.findChild<Viewer *>("textBrowser");
    QVERIFY(restoredAction && restoredViewer);
    QVERIFY(!restoredAction->isChecked());
    QCOMPARE(restoredViewer->lineWrapMode(), QTextEdit::NoWrap);

    restoredAction->trigger();
    QVERIFY(restoredAction->isChecked());
    QCOMPARE(restoredViewer->lineWrapMode(), QTextEdit::WidgetWidth);
    QVERIFY(testConfig(application).wordWrap());
}

void MainWindowTest::encodingMenu_reloadsText_data()
{
    QTest::addColumn<QByteArray>("encoding");
    QTest::addColumn<QByteArray>("bytes");
    QTest::newRow("automatic") << QByteArray() << QByteArray::fromHex("feff4e2d6587");
    QTest::newRow("UTF-8") << QByteArray("UTF-8") << QByteArray::fromHex("efbbbfe4b8ade69687");
#ifdef Q_OS_WIN
    QTest::newRow("ANSI") << QByteArray("ANSI") << QStringLiteral("\u4e2d\u6587 caf\u00e9").toLocal8Bit();
#endif
    QTest::newRow("GB18030") << QByteArray("GB18030") << QByteArray::fromHex("d6d0cec4");
    QTest::newRow("UTF-16 BOM LE") << QByteArray("UTF-16") << QByteArray::fromHex("fffe2d4e8765");
    QTest::newRow("UTF-16 BOM BE") << QByteArray("UTF-16") << QByteArray::fromHex("feff4e2d6587");
    QTest::newRow("UTF-16LE") << QByteArray("UTF-16LE") << QByteArray::fromHex("2d4e8765");
    QTest::newRow("UTF-16BE") << QByteArray("UTF-16BE") << QByteArray::fromHex("4e2d6587");
}

void MainWindowTest::encodingMenu_reloadsText()
{
    QFETCH(QByteArray, encoding);
    QFETCH(QByteArray, bytes);

    const QString application = uniqueName("encoding");
    MainWindow window(testConfig(application));
    window.init();
    auto * menu = window.findChild<QMenu *>("menu_Encoding");
    auto * automatic = window.findChild<QAction *>("actionEncodingAuto");
    auto * encodingStatus = window.findChild<QLabel *>("encodingStatusLabel");
    QVERIFY(menu && automatic && encodingStatus);
    QVERIFY(!menu->menuAction()->isEnabled());

    QAction * selected = nullptr;
    for (auto * action : menu->actions()) {
        if (action->data().toByteArray() == encoding) {
            selected = action;
            break;
        }
    }
    QVERIFY(selected != nullptr);
    if (encoding == "GB18030" && !selected->isVisible()) {
        QSKIP("This Qt build does not provide a GB18030 decoder");
    }
    QVERIFY(selected->isVisible());

    const QString path = createTestFile("encoding", "original text");
    QVERIFY(!path.isEmpty());
    QVERIFY(window.openFileForTesting(path));
    QVERIFY(menu->menuAction()->isEnabled());
    QVERIFY(automatic->isChecked());

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
    file.close();

    selected->trigger();
    for (const auto * action : menu->actions()) {
        QCOMPARE(action->isChecked(), action == selected);
    }
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    QVERIFY(viewer != nullptr);
    const QString expected = encoding == "ANSI" ? QString::fromLocal8Bit(bytes)
                                                : QStringLiteral("\u4e2d\u6587");
    QCOMPARE(viewer->toPlainText(), expected);
    const QString expectedEncoding = encoding.isEmpty() ? QString("UTF-16BE")
                                                         : QString::fromLatin1(encoding);
    QCOMPARE(encodingStatus->text(), expectedEncoding);
    QVERIFY(recentPaths(testConfig(application)).isEmpty());

    QVERIFY(window.openFileForTesting(path));
    QVERIFY(automatic->isChecked());
    QCOMPARE(selected->isChecked(), selected == automatic);

    auto * close = window.findChild<QAction *>("actionClose");
    QVERIFY(close != nullptr);
    close->trigger();
    QVERIFY(!menu->menuAction()->isEnabled());
    QCOMPARE(encodingStatus->text(), QStringLiteral("\u2014"));
    QCOMPARE(recentPaths(testConfig(application)), QStringList{path});
}

void MainWindowTest::encodingMenu_preservesDocumentOnInvalidInput()
{
    const QString invalidPath = createTestFilePath("encoding_invalid");
    QFile file(invalidPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(QByteArray::fromHex("fffe2d4e8765")), 6);
    file.close();

    const QString application = uniqueName("encoding_invalid");
    MainWindow window(testConfig(application));
    window.init();
    QVERIFY(window.openFileForTesting(invalidPath));
    auto * utf8 = window.findChild<QAction *>("actionEncodingUtf8");
    auto * utf16 = window.findChild<QAction *>("actionEncodingUtf16");
    QVERIFY(utf8 && utf16);
    utf16->trigger();
    QVERIFY(utf16->isChecked());

    QString warning;
    QTimer::singleShot(0, [&warning] {
        auto * message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(message != nullptr);
        warning = message->text();
        message->accept();
    });
    utf8->trigger();
    QVERIFY(warning.contains("UTF-8"));
    QVERIFY(utf16->isChecked());
    QVERIFY(!utf8->isChecked());
    auto * encodingStatus = window.findChild<QLabel *>("encodingStatusLabel");
    QVERIFY(encodingStatus != nullptr);
    QCOMPARE(encodingStatus->text(), QString("UTF-16"));

    auto * viewer = window.findChild<Viewer *>("textBrowser");
    QVERIFY(viewer != nullptr);
    QCOMPARE(viewer->toPlainText(), QStringLiteral("\u4e2d\u6587"));
    QVERIFY(recentPaths(testConfig(application)).isEmpty());
}

void MainWindowTest::init_selectsSystemLanguageByDefault()
{
    MainWindow window(testConfig(uniqueName("language")));
    window.init();

    auto * systemAction = window.findChild<QAction *>("actionLanguageSystem");
    auto * englishAction = window.findChild<QAction *>("actionLanguageEnglish");
    auto * chineseAction = window.findChild<QAction *>("actionLanguageSimplifiedChinese");

    QVERIFY(systemAction != nullptr);
    QVERIFY(englishAction != nullptr);
    QVERIFY(chineseAction != nullptr);

    QVERIFY(systemAction->isChecked());
    QVERIFY(!englishAction->isChecked());
    QVERIFY(!chineseAction->isChecked());
}

void MainWindowTest::openDialog_startsInDocuments()
{
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!QFileInfo(documents).isDir()) {
        QSKIP("Documents directory does not exist");
    }
    MainWindow window(testConfig(uniqueName("openDialog")));
    window.init();
    auto * action = window.findChild<QAction *>("actionOpen");
    QVERIFY(action);

    const auto attribute = Qt::AA_DontUseNativeDialogs;
    const bool wasSet = QCoreApplication::testAttribute(attribute);
    QCoreApplication::setAttribute(attribute);
    QString directory;
    QTimer::singleShot(0, &window, [&] {
        if (auto * dialog = window.findChild<QFileDialog *>()) {
            directory = dialog->directory().absolutePath();
            dialog->reject();
        }
    });
    action->trigger();
    QCoreApplication::setAttribute(attribute, wasSet);
    QCOMPARE(directory, QDir(documents).absolutePath());
}

void MainWindowTest::reloadShortcut_readsCurrentFileWithSelectedEncoding()
{
    MainWindow window(testConfig(uniqueName("reload")));
    window.init();
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * menu = window.findChild<QMenu *>("menu_View");
    auto * reload = window.findChild<QAction *>("actionReload");
    auto * font = window.findChild<QAction *>("actionFont");
    auto * encoding = window.findChild<QAction *>("actionEncodingUtf16Le");
    auto * close = window.findChild<QAction *>("actionClose");
    QVERIFY(viewer && menu && reload && font && encoding && close);

    const auto actions = menu->actions();
    const int index = actions.indexOf(reload);
    QVERIFY(index > 0 && index + 2 < actions.size());
    QVERIFY(actions.at(index - 1)->isSeparator());
    QVERIFY(actions.at(index + 1)->isSeparator());
    QCOMPARE(actions.at(index + 2), font);
    QVERIFY(!reload->isEnabled());

    const QString path = createTestFile("reload", "AB");
    QVERIFY(!path.isEmpty());
    QVERIFY(window.openFileForTesting(path));
    QVERIFY(reload->isEnabled());
    encoding->trigger();
    QVERIFY(encoding->isChecked());

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    const auto bytes = QByteArray::fromHex("2d4e8765");
    QCOMPARE(file.write(bytes), bytes.size());
    file.close();

    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    bool sawWaitCursor = false;
    connect(viewer->document(), &QTextDocument::contentsChanged, &window, [&] {
        const auto * cursor = QApplication::overrideCursor();
        sawWaitCursor |= cursor && cursor->shape() == Qt::WaitCursor;
    });
    QTest::keyClick(viewer, Qt::Key_F5);
    QVERIFY(sawWaitCursor);
    QVERIFY(!QApplication::overrideCursor());
    QCOMPARE(viewer->toPlainText(), QStringLiteral("\u4e2d\u6587"));
    QVERIFY(encoding->isChecked());

    QVERIFY(file.resize(0));
    bool warningWithNormalCursor = false;
    QTimer::singleShot(0, &window, [&] {
        if (auto * warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            warningWithNormalCursor = !QApplication::overrideCursor();
            warning->accept();
        }
    });
    reload->trigger();
    QVERIFY(warningWithNormalCursor);
    QCOMPARE(viewer->toPlainText(), QStringLiteral("\u4e2d\u6587"));

    close->trigger();
    QVERIFY(!reload->isEnabled());
}

void MainWindowTest::fileWatcher_promptsWithoutReloading()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath("current.txt");
    const QString other = directory.filePath("other.txt");
    const auto writeFile = [](const QString & filename, const QByteArray & content) {
        QFile file(filename);
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
            && file.write(content) == content.size() && file.flush();
    };
    QVERIFY(writeFile(path, "original"));

    MainWindow window(testConfig(uniqueName("fileWatcher")));
    window.init();
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * bar = window.findChild<QWidget *>("fileChangeBar");
    auto * reload = window.findChild<QPushButton *>("reloadChangedFileButton");
    auto * dismiss = window.findChild<QToolButton *>("dismissFileChangeButton");
    auto * close = window.findChild<QAction *>("actionClose");
    QVERIFY(viewer && bar && reload && dismiss && close);
    QVERIFY(window.openFileForTesting(path));
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    QVERIFY(bar->isHidden());

    QVERIFY(writeFile(other, "another file"));
    QTest::qWait(250);
    QVERIFY(bar->isHidden());

    QVERIFY(writeFile(path, "updated in place"));
    QTRY_VERIFY(bar->isVisible());
    QCOMPARE(reload->width(), reload->sizeHint().width());
    const int textWidth = reload->fontMetrics().horizontalAdvance(reload->text());
    QVERIFY(qAbs(reload->width() - textWidth - 26) <= 2);
    QVERIFY(window.statusBar()->currentMessage().isEmpty());
    QVERIFY(!QApplication::activeModalWidget());
    QVERIFY(writeFile(path, "updated again while the bar is shown"));
    dismiss->click();
    QTest::qWait(250);
    QVERIFY(bar->isHidden());
    QCOMPARE(viewer->toPlainText(), QString("original"));

    QSaveFile replacement(path);
    QVERIFY(replacement.open(QIODevice::WriteOnly));
    const QByteArray replacementText("replaced");
    QCOMPARE(replacement.write(replacementText), replacementText.size());
    QVERIFY(replacement.commit());
    QTRY_VERIFY(bar->isVisible());
    QCOMPARE(viewer->toPlainText(), QString("original"));
    reload->click();
    QVERIFY(bar->isHidden());
    QCOMPARE(viewer->toPlainText(), QString("replaced"));

    QVERIFY(writeFile(path, "updated after reloading"));
    QTRY_VERIFY(bar->isVisible());
    QTest::keyClick(viewer, Qt::Key_F5);
    QVERIFY(bar->isHidden());
    QCOMPARE(viewer->toPlainText(), QString("updated after reloading"));

    QVERIFY(writeFile(path, "changed before switching"));
    QTRY_VERIFY(bar->isVisible());
    QVERIFY(window.openFileForTesting(other));
    QVERIFY(bar->isHidden());
    QVERIFY(QFile::remove(other));
    QTRY_VERIFY(bar->isVisible());
    QCOMPARE(viewer->toPlainText(), QString("another file"));
    dismiss->click();
    QVERIFY(bar->isHidden());
    QVERIFY(writeFile(other, "recreated"));
    QTRY_VERIFY(bar->isVisible());
    close->trigger();
    QVERIFY(bar->isHidden());
}

void MainWindowTest::openFile_loadsNormalTextAndUpdatesWindowState()
{
    QString const path = createTestFile("sample", "hello\nworld");
    QVERIFY(!path.isEmpty());

    QString const application = uniqueName("open_success");
    MainWindow window(testConfig(application));
    window.init();

    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * closeAction = window.findChild<QAction *>("actionClose");
    QVERIFY(viewer != nullptr);
    QVERIFY(closeAction != nullptr);

    QVERIFY(window.openFileForTesting(path));

    QCOMPARE(viewer->toPlainText(), QString("hello\nworld"));
    QCOMPARE(window.windowTitle(), QString("Text Viewer - [%1]").arg(QFileInfo(path).fileName()));
    QVERIFY(closeAction->isEnabled());
    QCOMPARE(statusBarDocumentText(window), QString("Text size: 12"));

    Config reloaded = testConfig(application);
    QVERIFY(recentPaths(reloaded).isEmpty());
}

void MainWindowTest::openFile_rejectsEmptyFile()
{
    QString const path = createTestFile("empty", "");
    QVERIFY(!path.isEmpty());

    QString const application = uniqueName("open_empty");
    MainWindow window(testConfig(application));
    window.init();

    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * closeAction = window.findChild<QAction *>("actionClose");
    QVERIFY(viewer != nullptr);
    QVERIFY(closeAction != nullptr);

    QCOMPARE(openFileAndCaptureWarning(window, path), QString("It's an empty file."));
    QVERIFY(viewer->toPlainText().isEmpty());
    QCOMPARE(window.windowTitle(), QString("Text Viewer"));
    QVERIFY(!closeAction->isEnabled());
    QCOMPARE(statusBarDocumentText(window), QString("(No document)"));

    Config reloaded = testConfig(application);
    QVERIFY(recentPaths(reloaded).isEmpty());
}

void MainWindowTest::openFile_rejectsMissingFile()
{
    QString const path = createTestFilePath("missing");
    QString const application = uniqueName("open_missing");
    MainWindow window(testConfig(application));
    window.init();

    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * closeAction = window.findChild<QAction *>("actionClose");
    QVERIFY(viewer != nullptr);
    QVERIFY(closeAction != nullptr);

    QCOMPARE(openFileAndCaptureWarning(window, path), QString("Open file failed."));
    QVERIFY(viewer->toPlainText().isEmpty());
    QCOMPARE(window.windowTitle(), QString("Text Viewer"));
    QVERIFY(!closeAction->isEnabled());
    QCOMPARE(statusBarDocumentText(window), QString("(No document)"));

    Config reloaded = testConfig(application);
    QVERIFY(recentPaths(reloaded).isEmpty());
}

void MainWindowTest::openFile_usesInjectedValidator()
{
    QString const path = createTestFile("validator", "small");
    QVERIFY(!path.isEmpty());

    QString const application = uniqueName("open_validator");
    MainWindow window(testConfig(application));
    window.init();

    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * closeAction = window.findChild<QAction *>("actionClose");
    QVERIFY(viewer != nullptr);
    QVERIFY(closeAction != nullptr);

    QCOMPARE(openFileAndCaptureWarning(window, path, &rejectAsTooLarge), QString("Too large file."));
    QVERIFY(viewer->toPlainText().isEmpty());
    QCOMPARE(window.windowTitle(), QString("Text Viewer"));
    QVERIFY(!closeAction->isEnabled());
    QCOMPARE(statusBarDocumentText(window), QString("(No document)"));

    Config reloaded = testConfig(application);
    QVERIFY(recentPaths(reloaded).isEmpty());
}

void MainWindowTest::closingFiles_updatesRecentMenuAndDeduplicates()
{
    QString const firstPath = createTestFile("first", "first");
    QString const secondPath = createTestFile("second", "second");
    QVERIFY(!firstPath.isEmpty());
    QVERIFY(!secondPath.isEmpty());

    QString const application = uniqueName("recent_dedup");
    MainWindow window(testConfig(application));
    window.init();

    QVERIFY(window.openFileForTesting(firstPath));
    QVERIFY(recentPaths(testConfig(application)).isEmpty());
    QVERIFY(window.openFileForTesting(secondPath));
    QCOMPARE(recentPaths(testConfig(application)), QStringList{firstPath});
    QVERIFY(window.openFileForTesting(firstPath));
    const QStringList beforeClose{secondPath, firstPath};
    QCOMPARE(recentPaths(testConfig(application)), beforeClose);

    auto * menu = window.findChild<QMenu *>("menu_File");
    auto * close = window.findChild<QAction *>("actionClose");
    QVERIFY(menu && close);
    close->trigger();

    QList<QAction *> const actions = recentFileActions(*menu);
    QCOMPARE(actions.size(), 2);
    QCOMPARE(actions[0]->text(), QString("1 - %1").arg(firstPath));
    QCOMPARE(actions[1]->text(), QString("2 - %1").arg(secondPath));

    Config reloaded = testConfig(application);
    QStringList const expectedRecentFiles{firstPath, secondPath};
    QCOMPARE(recentPaths(reloaded), expectedRecentFiles);
}

void MainWindowTest::recentMenuAction_promotesEntryOnlyAfterClose()
{
    QString const firstPath = createTestFile("reopen_first", "alpha");
    QString const secondPath = createTestFile("reopen_second", "beta");
    QVERIFY(!firstPath.isEmpty());
    QVERIFY(!secondPath.isEmpty());

    QString const application = uniqueName("recent_reopen");
    MainWindow window(testConfig(application));
    window.init();

    QVERIFY(window.openFileForTesting(firstPath));
    QVERIFY(window.openFileForTesting(secondPath));

    auto * menu = window.findChild<QMenu *>("menu_File");
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * close = window.findChild<QAction *>("actionClose");
    QVERIFY(menu && viewer && close);
    close->trigger();

    QList<QAction *> actions = recentFileActions(*menu);
    QCOMPARE(actions.size(), 2);

    actions[1]->trigger();

    QCOMPARE(viewer->toPlainText(), QString("alpha"));
    QCOMPARE(
        window.windowTitle(),
        QString("Text Viewer - [%1]").arg(QFileInfo(firstPath).fileName()));
    const QStringList beforeClose{secondPath, firstPath};
    QCOMPARE(recentPaths(testConfig(application)), beforeClose);

    close->trigger();
    actions = recentFileActions(*menu);
    QCOMPARE(actions.size(), 2);
    QCOMPARE(actions[0]->text(), QString("1 - %1").arg(firstPath));
    QCOMPARE(actions[1]->text(), QString("2 - %1").arg(secondPath));

    Config reloaded = testConfig(application);
    QStringList const expectedRecentFiles{firstPath, secondPath};
    QCOMPARE(recentPaths(reloaded), expectedRecentFiles);
}

void MainWindowTest::recentFiles_canRemoveAndClearHistory()
{
    const QString firstPath = createTestFile("remove_recent", "first document");
    const QString currentPath = createTestFile("clear_recents", "current document");
    QVERIFY(!firstPath.isEmpty());
    QVERIFY(!currentPath.isEmpty());

    const QString application = uniqueName("manage_recents");
    MainWindow window(testConfig(application));
    window.init();

    auto * remove = window.findChild<QAction *>("actionRemoveRecentFile");
    auto * clear = window.findChild<QAction *>("actionClearRecentFiles");
    auto * menu = window.findChild<QMenu *>("menu_File");
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    auto * close = window.findChild<QAction *>("actionClose");
    QVERIFY(remove && clear && menu && viewer && close);
    QVERIFY(!remove->isEnabled());
    QVERIFY(!clear->isEnabled());

    QVERIFY(window.openFileForTesting(firstPath));
    QVERIFY(window.openFileForTesting(currentPath));
    close->trigger();
    QVERIFY(window.openFileForTesting(currentPath));
    QVERIFY(remove->isEnabled());
    QVERIFY(clear->isEnabled());
    QCOMPARE(recentFileActions(*menu).size(), 2);

    bool closeOnlyTitleBar = false;
    QTimer::singleShot(0, [&currentPath, &closeOnlyTitleBar] {
        auto * dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog != nullptr);
        closeOnlyTitleBar = hasCloseOnlyTitleBar(*dialog);
        dialog->setTextValue(currentPath);
        dialog->accept();
        QCOMPARE(dialog->layout()->contentsMargins(), QMargins(20, 20, 20, 20));
        QCOMPARE(dialog->layout()->spacing(), 12);
    });
    remove->trigger();
    QVERIFY(closeOnlyTitleBar);
    QCOMPARE(recentFileActions(*menu).size(), 1);
    QCOMPARE(recentPaths(testConfig(application)), QStringList{firstPath});
    QCOMPARE(viewer->toPlainText(), QString("current document"));

    close->trigger();
    const QStringList restored{currentPath, firstPath};
    QCOMPARE(recentPaths(testConfig(application)), restored);
    QVERIFY(window.openFileForTesting(currentPath));

    clear->trigger();
    QVERIFY(recentFileActions(*menu).isEmpty());
    QVERIFY(recentPaths(testConfig(application)).isEmpty());
    QVERIFY(!remove->isEnabled());
    QVERIFY(!clear->isEnabled());
    QCOMPARE(viewer->toPlainText(), QString("current document"));
    QVERIFY(QFileInfo::exists(firstPath));
    QVERIFY(QFileInfo::exists(currentPath));

    close->trigger();
    QCOMPARE(recentFileActions(*menu).size(), 1);
    QCOMPARE(recentPaths(testConfig(application)), QStringList{currentPath});
    QVERIFY(testConfig(application).recentDocuments().first().anchor.position >= 0);
}

void MainWindowTest::failedRecentOpen_preservesHistoryAndDocument()
{
    const QString current = createTestFile("current", "current document");
    const QString missing = createTestFilePath("missing_recent");
    const QString application = uniqueName("failed_recent");
    auto config = testConfig(application);
    config.setRecentDocuments({{missing, {25, "UTF-8", "before", "after"}}});
    MainWindow window(config);
    window.init();
    QVERIFY(window.openFileForTesting(current));
    auto * menu = window.findChild<QMenu *>("menu_File");
    auto * viewer = window.findChild<Viewer *>("textBrowser");
    QVERIFY(menu && viewer);
    const auto actions = recentFileActions(*menu);
    QCOMPARE(actions.size(), 1);
    QTimer::singleShot(0, [] {
        auto * message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(message != nullptr);
        message->accept();
    });
    actions.first()->trigger();
    QCOMPARE(viewer->toPlainText(), QString("current document"));
    const auto documents = config.recentDocuments();
    QCOMPARE(documents.size(), 1);
    QCOMPARE(documents.first().path, missing);
    QCOMPARE(documents.first().anchor.position, 25);
}

void MainWindowTest::readingPosition_restoresAcrossWordWrap_data()
{
    QTest::addColumn<bool>("initialWrap");
    QTest::newRow("wrap to no wrap") << true;
    QTest::newRow("no wrap to wrap") << false;
}

void MainWindowTest::readingPosition_restoresAcrossWordWrap()
{
    QFETCH(bool, initialWrap);
    const QString before = QString("short line\n").repeated(40);
    const QString content = before + QString("abcdefghij").repeated(500)
                            + '\n' + QString("last line\n").repeated(100);
    const QString path = createTestFile("reading_position", content);
    QVERIFY(!path.isEmpty());
    const QString application = uniqueName("reading_position");
    auto config = testConfig(application);
    config.setWordWrap(initialWrap);

    {
        MainWindow window(config);
        window.init();
        window.resize(650, 400);
        window.show();
        QVERIFY(window.openFileForTesting(path));
        auto * viewer = window.findChild<Viewer *>("textBrowser");
        QVERIFY(viewer != nullptr);
        QTextCursor target(viewer->document());
        target.setPosition(before.size() + 2100);
        viewer->setTextCursor(target);
        viewer->ensureCursorVisible();
        auto * vertical = viewer->verticalScrollBar();
        vertical->setValue(vertical->value() + viewer->cursorRect(target).top());
        if (!initialWrap) {
            auto * horizontal = viewer->horizontalScrollBar();
            horizontal->setValue(horizontal->value() + viewer->cursorRect(target).left());
        }
        const int expectedPosition = viewer->readingAnchor().position;
        QVERIFY2(expectedPosition > before.size() + 1000,
                 qPrintable(QString("position = %1, target = %2, target rect = (%3, %4)")
                                .arg(expectedPosition)
                                .arg(target.position())
                                .arg(viewer->cursorRect(target).left())
                                .arg(viewer->cursorRect(target).top())));
        QVERIFY(window.close());
        const auto records = config.recentDocuments();
        QCOMPARE(records.size(), 1);
        QCOMPARE(records.first().anchor.position, expectedPosition);
        QCOMPARE(records.first().anchor.encoding, QString("UTF-8"));
    }

    config.setWordWrap(!initialWrap);
    MainWindow reopened(config);
    reopened.init();
    reopened.resize(720, 430);
    reopened.show();
    auto * fileMenu = reopened.findChild<QMenu *>("menu_File");
    auto * viewer = reopened.findChild<Viewer *>("textBrowser");
    QVERIFY(fileMenu && viewer);
    const auto actions = recentFileActions(*fileMenu);
    QCOMPARE(actions.size(), 1);
    actions.first()->trigger();

    QTextCursor anchor(viewer->document());
    const int savedPosition = config.recentDocuments().first().anchor.position;
    anchor.setPosition(savedPosition);
    const QRect rect = viewer->cursorRect(anchor);
    QVERIFY2(qAbs(rect.top()) <= 2, qPrintable(QString("top = %1").arg(rect.top())));
    QVERIFY(rect.left() >= 0);
    QVERIFY(rect.right() < viewer->viewport()->width());
    QVERIFY(!viewer->textCursor().hasSelection());
    if (initialWrap) {
        QVERIFY(viewer->horizontalScrollBar()->value() > 0);
    }

    const int livePosition = viewer->readingAnchor().position;
    auto * utf8 = reopened.findChild<QAction *>("actionEncodingUtf8");
    QVERIFY(utf8 != nullptr);
    utf8->trigger();
    anchor = QTextCursor(viewer->document());
    anchor.setPosition(livePosition);
    QVERIFY(qAbs(viewer->cursorRect(anchor).top()) <= 2);
    QCOMPARE(config.recentDocuments().first().anchor.position, savedPosition);
}

void MainWindowTest::exiting_persistsGeometryAndCurrentDocument_data()
{
    QTest::addColumn<bool>("useExitAction");
    QTest::newRow("close window") << false;
    QTest::newRow("file menu exit") << true;
}

void MainWindowTest::exiting_persistsGeometryAndCurrentDocument()
{
    QFETCH(bool, useExitAction);
    QString const application = uniqueName("geometry");

    MainWindow window(testConfig(application));
    window.init();
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    const QString path = createTestFile("window_close", "current document");
    QVERIFY(!path.isEmpty());
    QVERIFY(window.openFileForTesting(path));
    QVERIFY(recentPaths(testConfig(application)).isEmpty());

    window.resize(640, 480);
    QByteArray const expected = window.saveGeometry();

    if (useExitAction) {
        auto * exitAction = window.findChild<QAction *>("actionExit");
        QVERIFY(exitAction != nullptr);
        exitAction->trigger();
    } else {
        QVERIFY(window.close());
    }
    QVERIFY(window.isHidden());

    Config reloaded = testConfig(application);
    QCOMPARE(reloaded.windowGeometry(), expected);
    QCOMPARE(recentPaths(reloaded), QStringList{path});
    QVERIFY(reloaded.recentDocuments().first().anchor.position >= 0);
}

QTEST_MAIN(MainWindowTest)
#include "test_mainwindow.moc"
