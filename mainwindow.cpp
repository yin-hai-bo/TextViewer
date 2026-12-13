#include "mainwindow.h"

#include "aboutbox.h"
#include "lineheightdialog.h"
#include "ui_mainwindow.h"
#include "utils.h"

#include <QActionGroup>
#include <QApplication>
#include <QDragEnterEvent>
#include <QFile>
#include <QFileDialog>
#include <QFontDialog>
#include <QInputDialog>
#include <QLayout>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QScopeGuard>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTextStream>
#include <QToolButton>
#include <QtGlobal>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringDecoder>
#else
#include <QTextCodec>
#endif

constexpr qint64 MAX_FILE_LENGTH = 1024L * 1024 * 80;
constexpr int MAX_RECENT_FILES = 5;
constexpr Qt::WindowFlags INPUT_DIALOG_FLAGS = Qt::Dialog | Qt::CustomizeWindowHint
    | Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowCloseButtonHint
    | Qt::MSWindowsFixedSizeDialogHint;

static QString s_windowTitle;

static void setInputDialogSpacing(QInputDialog & dialog)
{
    constexpr int MARGIN = 20;
    constexpr int SPACING = 12;
    // QInputDialog creates its layout when first asked for its size hint.
    dialog.sizeHint();
    dialog.layout()->setContentsMargins(MARGIN, MARGIN, MARGIN, MARGIN);
    dialog.layout()->setSpacing(SPACING);
}

enum StatusBarLabel {
    DOCUMENT_LENGTH,
    READING_PROGRESS,
    AUTO_SCROLLING,
    CLICK_TO_AUTO_SCROLLING,
};

static void setTextBrowserLineHeight(QTextBrowser * tb, int value)
{
    QTextBlockFormat blockFormat;
    blockFormat.setLineHeight(value, QTextBlockFormat::ProportionalHeight);

    QTextCursor cursor(tb->document());
    cursor.select(QTextCursor::Document);
    cursor.mergeBlockFormat(blockFormat);
}

static bool isWindowVisibleOnAnyScreen(const QRect & rect)
{
    static constexpr int MIN_VISIBLE_SIZE = 80;

    for (QScreen * screen : QGuiApplication::screens()) {
        QRect const visible = rect.intersected(screen->availableGeometry());
        if (visible.width() >= MIN_VISIBLE_SIZE && visible.height() >= MIN_VISIBLE_SIZE) {
            return true;
        }
    }

    return false;
}

static QRect centeredWindowRect(const QSize & size)
{
    QRect const available = QGuiApplication::primaryScreen()->availableGeometry();
    QSize const boundedSize(
        qMin(size.width(), available.width()),
        qMin(size.height(), available.height()));
    QPoint const topLeft(
        available.center().x() - boundedSize.width() / 2,
        available.center().y() - boundedSize.height() / 2);
    return QRect(topLeft, boundedSize);
}

MainWindow::MainWindow(const Config & config, QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow{})
    , config_(config)
{
    ui->setupUi(this);
    ui->fileChangeBar->hide();
    updateFileChangeBarStyle();
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QApplication::styleHints(), &QStyleHints::colorSchemeChanged,
            this, &MainWindow::updateFileChangeBarStyle);
#endif
    connect(ui->reloadChangedFileButton, &QPushButton::clicked,
            this, &MainWindow::on_actionReload_triggered);
    connect(ui->dismissFileChangeButton, &QToolButton::clicked,
            this, &MainWindow::dismissFileChange);
    constexpr int FILE_WATCH_DELAY_MS = 100;
    fileWatchTimer_.setSingleShot(true);
    fileWatchTimer_.setInterval(FILE_WATCH_DELAY_MS);
    connect(&fileWatchTimer_, &QTimer::timeout, this, &MainWindow::checkWatchedFile);
    connect(&fileWatcher_, &QFileSystemWatcher::fileChanged, this, [this](const QString & path) {
        if (path == fileName_) {
            fileChangePending_ = true;
            fileWatchTimer_.start();
        }
    });
    connect(&fileWatcher_, &QFileSystemWatcher::directoryChanged, this, [this](const QString & path) {
        if (isFileOpened() && path == QFileInfo(fileName_).absolutePath()
            && !fileWatchTimer_.isActive()) {
            fileWatchTimer_.start();
        }
    });
    setAcceptDrops(true);
    ui->textBrowser->setAcceptDrops(false);
    addDocumentJumpShortcut(
        QKeySequence(Qt::CTRL | Qt::Key_Home), &MainWindow::jumpToDocumentStart);
    addDocumentJumpShortcut(
        QKeySequence(Qt::CTRL | Qt::Key_End), &MainWindow::jumpToDocumentEnd);
    for (QAction * action : findChildren<QAction *>()) {
        if (!action->shortcuts().isEmpty()) {
            action->installEventFilter(this);
        }
    }
    for (QMenu * menu : ui->menubar->findChildren<QMenu *>()) {
        connect(menu, &QMenu::aboutToShow, this, [this] {
            if (ui->textBrowser->isAutoScrollState()) {
                ui->textBrowser->stopAutoScroll();
            }
        });
    }
    recentList_.reset(new RecentList(
        MAX_RECENT_FILES,
        *this,
        *ui->menu_File));
    s_windowTitle = this->windowTitle();
}

MainWindow::~MainWindow() = default;

void MainWindow::addDocumentJumpShortcut(
    const QKeySequence & shortcut, void (MainWindow::*jump)())
{
    auto * action = new QAction(this);
    action->setShortcut(shortcut);
    addAction(action);
    connect(action, &QAction::triggered, this, jump);
}

void MainWindow::jumpToDocumentStart()
{
    auto * verticalBar = ui->textBrowser->verticalScrollBar();
    auto * horizontalBar = ui->textBrowser->horizontalScrollBar();
    verticalBar->setValue(verticalBar->minimum());
    horizontalBar->setValue(horizontalBar->minimum());
}

void MainWindow::jumpToDocumentEnd()
{
    auto * bar = ui->textBrowser->verticalScrollBar();
    bar->setValue(bar->maximum());
}

static QString droppedFilePath(const QMimeData & data)
{
    const auto urls = data.urls();
    if (urls.size() != 1 || !urls.front().isLocalFile()) {
        return QString();
    }

    const QString path = urls.front().toLocalFile();
    return QFileInfo(path).isFile() ? path : QString();
}

void MainWindow::dragEnterEvent(QDragEnterEvent * event)
{
    if (!droppedFilePath(*event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent * event)
{
    const QString path = droppedFilePath(*event->mimeData());
    if (path.isEmpty()) {
        return;
    }

    if (ui->textBrowser->isAutoScrollState()) {
        ui->textBrowser->stopAutoScroll();
    }
    if (openFile(path)) {
        event->acceptProposedAction();
    }
}

bool MainWindow::eventFilter(QObject * watched, QEvent * event)
{
    if (event->type() == QEvent::Shortcut && ui->textBrowser->isAutoScrollState()) {
        ui->textBrowser->stopAutoScroll();
    }
    return QMainWindow::eventFilter(watched, event);
}

QString MainWindow::validateFile(const QFile & file)
{
    qint64 const fileLength = file.size();
    if (fileLength == 0) {
        return tr("It's an empty file.");
    }

    if (fileLength > MAX_FILE_LENGTH) {
        return tr("Too large file.");
    }

    return QString();
}

void MainWindow::init()
{
    initWindowState();
    initStatusBar();
    initTextBrowser();
    initRecentFilesMenu();
    initEncodingMenu();
    initLanguageMenu();
    setLanguage(config_.language());
    initThemeMenu();
    on_actionClose_triggered();
}

void MainWindow::closeEvent(QCloseEvent * event)
{
    if (isFileOpened()) {
        on_actionClose_triggered();
    }
    config_.setWindowGeometry(this->saveGeometry());
    QMainWindow::closeEvent(event);
}

void MainWindow::on_actionExit_triggered()
{
    this->close();
}

void MainWindow::on_actionOpen_triggered()
{
    const QString directory = openDialogShown_
        ? QString() : QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    openDialogShown_ = true;
    const QString filename = QFileDialog::getOpenFileName(
        this,
        tr("Open a text file to view"),
        directory,
        tr("Text files (*.txt);;All files (*)"),
        nullptr);
    if (!filename.isEmpty()) {
        openFile(filename);
    }
}

void MainWindow::initEncodingMenu()
{
    ui->actionEncodingUtf8->setData(QByteArray("UTF-8"));
    ui->actionEncodingGb18030->setData(QByteArray("GB18030"));
    ui->actionEncodingUtf16->setData(QByteArray("UTF-16"));
    ui->actionEncodingUtf16Le->setData(QByteArray("UTF-16LE"));
    ui->actionEncodingUtf16Be->setData(QByteArray("UTF-16BE"));
    ui->actionEncodingAnsi->setData(QByteArray("ANSI"));

    auto * group = new QActionGroup(ui->menu_Encoding);
    for (auto * action : ui->menu_Encoding->actions()) {
        action->setCheckable(true);
        group->addAction(action);
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    ui->actionEncodingGb18030->setVisible(QStringDecoder("GB18030").isValid());
#else
    ui->actionEncodingGb18030->setVisible(QTextCodec::codecForName("GB18030") != nullptr);
#endif
#ifndef Q_OS_WIN
    ui->actionEncodingAnsi->setVisible(false);
#endif
}

void MainWindow::updateEncodingMenu()
{
    for (auto * action : ui->menu_Encoding->actions()) {
        if (action->data().toByteArray() == fileEncoding_) {
            action->setChecked(true);
            return;
        }
    }
}

void MainWindow::on_menu_Encoding_triggered(QAction * action)
{
    if (isFileOpened()) {
        const QString filename = fileName_;
        if (!openFile(filename, &MainWindow::validateFile, action->data().toByteArray())) {
            updateEncodingMenu();
        }
    }
}

bool MainWindow::openFileForTesting(const QString & filename)
{
    return openFile(filename);
}

bool MainWindow::openFileForTesting(const QString & filename, FileValidator validator)
{
    return openFile(filename, validator);
}

bool MainWindow::openFile(const QString & filename)
{
    return openFile(filename, &MainWindow::validateFile);
}

static bool readWithEncoding(QFile & file, const QByteArray & encoding, QString & text)
{
    const QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        return false;
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    constexpr auto flags = QStringConverter::Flag::Stateless;
    auto decoder = encoding == "ANSI"
        ? QStringDecoder(QStringConverter::System, flags)
        : QStringDecoder(encoding.constData(), flags);
    if (!decoder.isValid()) {
        return false;
    }
    text = decoder(data);
    return !decoder.hasError();
#else
    auto * codec = encoding == "ANSI" ? QTextCodec::codecForLocale()
                                      : QTextCodec::codecForName(encoding);
    if (!codec) {
        return false;
    }
    QTextCodec::ConverterState state;
    text = codec->toUnicode(data.constData(), data.size(), &state);
    return state.invalidChars == 0 && state.remainingChars == 0;
#endif
}

bool MainWindow::openFile(const QString & filename, FileValidator validator,
                          const QByteArray & encoding, bool showWaitCursor)
{
    const QFileInfo info(filename);
    const QString canonicalPath = info.canonicalFilePath();
    const QString path = canonicalPath.isEmpty() ? info.absoluteFilePath() : canonicalPath;
    QString errorMsg;
    do {
        if (showWaitCursor) {
            QApplication::setOverrideCursor(Qt::WaitCursor);
        }
        const auto restoreCursor = qScopeGuard([showWaitCursor] {
            if (showWaitCursor) {
                QApplication::restoreOverrideCursor();
            }
        });

        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            errorMsg = tr("Open file failed.");
            break;
        }

        errorMsg = validator(file);
        if (!errorMsg.isEmpty()) {
            break;
        }

        const QFileInfo snapshot(path);
        const qint64 loadedSize = file.size();
        const auto loadedModified = snapshot.lastModified();
        QString text;
        QString effectiveEncoding = QString::fromLatin1(encoding);
        if (encoding.isEmpty()) {
            QTextStream in(&file);
            text = in.readAll();
            if (file.error() != QFileDevice::NoError) {
                errorMsg = tr("Open file failed.");
                break;
            }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            effectiveEncoding = QString::fromLatin1(QStringConverter::nameForEncoding(in.encoding()));
#else
            if (auto * codec = in.codec()) {
                effectiveEncoding = QString::fromLatin1(codec->name());
            }
#endif
        } else if (!readWithEncoding(file, encoding, text)) {
            errorMsg = tr("Could not read the file using %1.").arg(QString::fromLatin1(encoding));
            break;
        }
        Viewer * const viewer = ui->textBrowser;
        const ReadingAnchor savedAnchor = recentList_->anchorForPath(path);
        ReadingAnchor liveAnchor;
        if (isFileOpened()) {
            if (fileName_ == path) {
                liveAnchor = viewer->readingAnchor();
            } else {
                recordCurrentDocument();
            }
        }
        viewer->setPlainText(text);

        this->setWindowTitle(
            QString("%1 - [%2]").arg(s_windowTitle).arg(QFileInfo(filename).fileName()));
        ui->actionClose->setEnabled(true);
        ui->actionReload->setEnabled(true);
        ui->menu_Search->setEnabled(true);
        ui->menu_Encoding->setEnabled(true);

        this->fileName_ = path;
        fileEncoding_ = encoding;
        effectiveEncoding_ = effectiveEncoding;
        updateEncodingMenu();
        this->fileSize_ = ui->textBrowser->document()->characterCount();
        refreshStatusBar();

        setTextBrowserLineHeight(viewer, config_.lineHeight());

        viewer->documentOpened();
        if (liveAnchor.position < 0 || !viewer->restoreReadingAnchor(liveAnchor)) {
            viewer->restoreReadingAnchor(savedAnchor);
        }

        resetFileWatch(loadedSize, loadedModified);
        return true;
    } while (false);

    QMessageBox::warning(this, QString(), errorMsg);
    return false;
}

void MainWindow::stopFileWatch()
{
    fileWatchTimer_.stop();
    const auto paths = fileWatcher_.files() + fileWatcher_.directories();
    if (!paths.isEmpty()) {
        fileWatcher_.removePaths(paths);
    }
    fileChangePending_ = false;
}

void MainWindow::resetFileWatch(qint64 size, const QDateTime & modified)
{
    stopFileWatch();
    ui->fileChangeBar->hide();
    observedFileSize_ = size;
    observedFileModified_ = modified;
    if (isFileOpened()) {
        fileWatcher_.addPath(QFileInfo(fileName_).absolutePath());
        if (QFileInfo(fileName_).isFile()) {
            fileWatcher_.addPath(fileName_);
        }
        checkWatchedFile();
    }
}

void MainWindow::checkWatchedFile()
{
    if (!isFileOpened() || !ui->fileChangeBar->isHidden()) {
        return;
    }

    const QFileInfo info(fileName_);
    const qint64 size = info.isFile() ? info.size() : -1;
    bool changed = fileChangePending_ || size != observedFileSize_
        || info.lastModified() != observedFileModified_;
    if (info.isFile() && !fileWatcher_.files().contains(fileName_)) {
        // Editors can replace the watched file with a new one at the same path.
        if (fileWatcher_.addPath(fileName_)) {
            changed = true;
        }
    }
    if (changed) {
        stopFileWatch();
        ui->fileChangeBar->show();
    }
}

void MainWindow::dismissFileChange()
{
    const QFileInfo info(fileName_);
    resetFileWatch(info.isFile() ? info.size() : -1, info.lastModified());
}

void MainWindow::updateFileChangeBarStyle()
{
    if (!ui->fileChangeBar) {
        return;
    }
    bool dark = palette().color(QPalette::Window).lightness()
        < palette().color(QPalette::WindowText).lightness();
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const auto scheme = QApplication::styleHints()->colorScheme();
    if (scheme != Qt::ColorScheme::Unknown) {
        dark = scheme == Qt::ColorScheme::Dark;
    }
#endif
    const auto style = QStringLiteral(R"(
        QFrame#fileChangeBar { background-color: %1; border: 1px solid %2; }
        QLabel#fileChangeLabel, QToolButton#dismissFileChangeButton { color: %3; }
        QPushButton#reloadChangedFileButton {
            color: %3;
            background-color: %4;
            border: 1px solid %2;
            padding: 4px 12px;
        }
        QPushButton#reloadChangedFileButton:hover,
        QToolButton#dismissFileChangeButton:hover { background-color: %1; }
        QPushButton#reloadChangedFileButton:pressed,
        QToolButton#dismissFileChangeButton:pressed { background-color: %2; }
        QPushButton#reloadChangedFileButton:focus { border-color: %3; }
    )").arg(dark ? "#243D40" : "#E6EFF8", dark ? "#516E71" : "#A9BED4",
            dark ? "#E1F3F2" : "#203B55", dark ? "#315356" : "#F4F8FC");
    if (ui->fileChangeBar->styleSheet() != style) {
        ui->fileChangeBar->setStyleSheet(style);
    }
}

static QString decideAutoScrollStateDescription(bool onOff, Viewer::Direction dir)
{
    if (!onOff) {
        static const QString EMPTY("");
        return EMPTY;
    }
    switch (dir) {
    case Viewer::Direction::Up:
        return QObject::tr("Auto Scrolling (UP)");
    case Viewer::Direction::Down:
        return QObject::tr("Auto Scrolling (DOWN)");
    default:
        return QObject::tr("Auto Scrolling");
    }
}

void MainWindow::refreshStatusBarAutoScrollState()
{
    this->statusBarLabels_[AUTO_SCROLLING]->setText(
        decideAutoScrollStateDescription(this->autoScrolling_, this->autoScrollDirection_));
}

void MainWindow::refreshStatusBar()
{
    refreshStatusBarReadingProgress();
    encodingStatusLabel_->setText(
        effectiveEncoding_.isEmpty() ? QStringLiteral("\u2014") : effectiveEncoding_);
    if (isFileOpened()) {
        statusBarLabels_[DOCUMENT_LENGTH]->setText(
            tr("Text size: %1").arg(QLocale::system().toString(fileSize_)));
        statusBarLabels_[CLICK_TO_AUTO_SCROLLING]->setText(
            tr("Click mouse middle button to on/off auto scrolling ..."));
    } else {
        statusBarLabels_[DOCUMENT_LENGTH]->setText(tr("(No document)"));
        statusBarLabels_[CLICK_TO_AUTO_SCROLLING]->setText("");
    }
}

void MainWindow::refreshStatusBarReadingProgress()
{
    auto * label = statusBarLabels_[READING_PROGRESS];
    if (!isFileOpened()) {
        label->clear();
        return;
    }

    const auto * bar = ui->textBrowser->verticalScrollBar();
    const int range = bar->maximum() - bar->minimum();
    const qint64 offset = bar->value() - bar->minimum();
    const int percent = range > 0 ? offset * 100 / range : 100;
    label->setText(QString::number(percent) + QLatin1Char('%'));
}

void MainWindow::on_actionClose_triggered()
{
    if (isFileOpened()) {
        recordCurrentDocument();
    }
    ui->textBrowser->documentClosed();

    this->setWindowTitle(s_windowTitle);
    ui->actionClose->setEnabled(false);
    ui->actionReload->setEnabled(false);
    ui->menu_Search->setEnabled(false);
    ui->menu_Encoding->setEnabled(false);

    fileName_.clear();
    resetFileWatch();
    fileEncoding_.clear();
    effectiveEncoding_.clear();
    updateEncodingMenu();
    fileSize_ = 0;
    refreshStatusBar();
}

void MainWindow::on_actionFind_triggered()
{
    findText({}, true);
}

void MainWindow::on_actionFindNext_triggered()
{
    findText({});
}

void MainWindow::on_actionFindPrevious_triggered()
{
    findText(QTextDocument::FindBackward);
}

void MainWindow::findText(QTextDocument::FindFlags flags, bool prompt)
{
    Viewer * const viewer = ui->textBrowser;
    if (!isFileOpened()) {
        return;
    }
    if (prompt || searchText_.isEmpty()) {
        QInputDialog dialog(this, INPUT_DIALOG_FLAGS);
        dialog.setWindowTitle(tr("Find"));
        dialog.setLabelText(tr("Find what:"));
        dialog.setTextValue(searchText_);
        setInputDialogSpacing(dialog);
        if (dialog.exec() != QDialog::Accepted || dialog.textValue().isEmpty()) {
            return;
        }
        searchText_ = dialog.textValue();
    }

    const QTextDocument * document = viewer->document();
    const QTextCursor cursor = viewer->textCursor();
    const bool backward = flags.testFlag(QTextDocument::FindBackward);
    const int start = backward ? cursor.selectionStart() : cursor.selectionEnd();
    QTextCursor match = document->find(searchText_, start, flags);
    if (match.isNull()) {
        const int boundary = backward ? document->characterCount() - 1 : 0;
        match = document->find(searchText_, boundary, flags);
    }
    if (match.isNull()) {
        QMessageBox::information(this, tr("Find"), tr("No matches found."));
        return;
    }
    viewer->setTextCursor(match);
    viewer->ensureCursorVisible();
}

void MainWindow::initWindowState()
{
    QByteArray const geometry = config_.windowGeometry();
    if (!geometry.isEmpty() && this->restoreGeometry(geometry)) {
        if (!this->isMaximized() && !isWindowVisibleOnAnyScreen(this->frameGeometry())) {
            QRect const fallback = centeredWindowRect(this->size());
            this->setGeometry(fallback);
        }
        return;
    }

    QRect const available = QGuiApplication::primaryScreen()->availableGeometry();
    QSize const defaultSize(available.width() / 2, available.height() / 2);
    QRect const fallback = centeredWindowRect(defaultSize);
    this->setGeometry(fallback);
}

void MainWindow::initStatusBar()
{
    Q_ASSERT(statusBarLabels_[0] == nullptr);

    QStatusBar * const sb = ui->statusbar;
    for (QLabel * & label : statusBarLabels_) {
        label = new QLabel(sb);
        label->setAlignment(Qt::AlignmentFlag::AlignCenter);
        label->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        sb->addWidget(label);
    }
    statusBarLabels_[READING_PROGRESS]->setObjectName("readingProgressStatusLabel");
    auto * bar = ui->textBrowser->verticalScrollBar();
    connect(bar, &QScrollBar::valueChanged, this, &MainWindow::refreshStatusBarReadingProgress);
    connect(bar, &QScrollBar::rangeChanged, this, &MainWindow::refreshStatusBarReadingProgress);

    encodingStatusLabel_ = new QLabel(sb);
    encodingStatusLabel_->setObjectName("encodingStatusLabel");
    encodingStatusLabel_->setContentsMargins(6, 0, 6, 0);
    sb->addPermanentWidget(encodingStatusLabel_);
}

void MainWindow::initTextBrowser()
{
    Viewer * const v = ui->textBrowser;
    v->setFont(config_.font());
    const bool wrap = config_.wordWrap();
    ui->actionWordWrap->setChecked(wrap);
    v->setLineWrapMode(wrap ? QTextEdit::WidgetWidth : QTextEdit::NoWrap);
    connect(v, &Viewer::autoScrollStateChangeSignal, this, &MainWindow::onAutoScrollingChanged);
}

void MainWindow::initRecentFilesMenu()
{
    recentList_->init(config_.recentDocuments());
    updateRecentFileActions();
}

void MainWindow::updateRecentFileActions()
{
    const bool hasRecents = !recentList_->isEmpty();
    ui->actionRemoveRecentFile->setEnabled(hasRecents);
    ui->actionClearRecentFiles->setEnabled(hasRecents);
}

void MainWindow::resetLanguage()
{
    if (translator_) {
        QApplication::removeTranslator(translator_.data());
        translator_.reset();
    }
}

void MainWindow::changeLanguage(const QStringList & uiLanguages)
{
    auto * candidate = new QTranslator;
    for (const QString & locale : uiLanguages) {
        const QString resName = ":/i18n/TextViewer_" + QLocale(locale).name();
        if (candidate->load(resName)) {
            resetLanguage();
            translator_.reset(candidate);
            QApplication::installTranslator(translator_.data());
            return;
        }
    }
    delete candidate;
}

void MainWindow::setLanguage(Config::Language language)
{
    switch (language) {
    case Config::Language::English:
        resetLanguage();
        break;
    case Config::Language::SimplifiedChinese:
        changeLanguage(QStringList{QString("zh-CN")});
        break;
    default:
        changeLanguage(QLocale::system().uiLanguages());
        break;
    }
}

void MainWindow::initLanguageMenu()
{
    QAction * const actions[]{
        ui->actionLanguageSystem, ui->actionLanguageEnglish, ui->actionLanguageSimplifiedChinese};

    QActionGroup * group = new QActionGroup(this);
    for (QAction * a : actions) {
        group->addAction(a);
        connect(a, &QAction::triggered, this, &MainWindow::onActionLanguageTriggered);
    }

    QAction * action;
    switch (config_.language()) {
    case Config::Language::English:
        action = ui->actionLanguageEnglish;
        break;
    case Config::Language::SimplifiedChinese:
        action = ui->actionLanguageSimplifiedChinese;
        break;
    default:
        action = ui->actionLanguageSystem;
        break;
    }
    action->setChecked(true);
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
static void applyTheme(Config::Theme theme)
{
    auto * hints = QApplication::styleHints();
    switch (theme) {
    case Config::Theme::Light:
        hints->setColorScheme(Qt::ColorScheme::Light);
        break;
    case Config::Theme::Dark:
        hints->setColorScheme(Qt::ColorScheme::Dark);
        break;
    default:
        hints->unsetColorScheme();
        break;
    }
}

void MainWindow::onActionThemeTriggered(QAction * action)
{
    const auto theme = static_cast<Config::Theme>(action->data().toInt());
    config_.setTheme(theme);
    applyTheme(theme);
}
#endif

void MainWindow::initThemeMenu()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    const Config::Theme selectedTheme = config_.theme();
    const struct {
        QAction * action;
        Config::Theme theme;
    } options[] = {
        {ui->actionThemeSystem, Config::Theme::System},
        {ui->actionThemeLight, Config::Theme::Light},
        {ui->actionThemeDark, Config::Theme::Dark},
    };

    auto * group = new QActionGroup(this);
    for (const auto & option : options) {
        group->addAction(option.action);
        option.action->setData(static_cast<int>(option.theme));
        option.action->setChecked(option.theme == selectedTheme);
    }
    connect(group, &QActionGroup::triggered, this, &MainWindow::onActionThemeTriggered);
    applyTheme(selectedTheme);
#else
    ui->menu_Theme->menuAction()->setVisible(false);
#endif
}

void MainWindow::recordCurrentDocument()
{
    auto anchor = ui->textBrowser->readingAnchor();
    anchor.encoding = effectiveEncoding_;
    recentList_->insertToFront({fileName_, anchor});
    saveRecentFiles();
}

void MainWindow::saveRecentFiles()
{
    config_.setRecentDocuments(recentList_->documents());
    updateRecentFileActions();
}

void MainWindow::on_actionRemoveRecentFile_triggered()
{
    const QStringList filenames = recentList_->paths();
    QInputDialog dialog(this, INPUT_DIALOG_FLAGS);
    dialog.setWindowTitle(tr("Remove Recent File"));
    dialog.setLabelText(tr("Recent file:"));
    dialog.setComboBoxItems(filenames);
    dialog.setTextValue(filenames.value(0));
    setInputDialogSpacing(dialog);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const int index = filenames.indexOf(dialog.textValue());
    if (index >= 0) {
        recentList_->erase(index);
        saveRecentFiles();
    }
}

void MainWindow::on_actionClearRecentFiles_triggered()
{
    recentList_->clear();
    saveRecentFiles();
}

void MainWindow::on_actionReload_triggered()
{
    if (isFileOpened()) {
        const QString filename = fileName_;
        if (!openFile(filename, &MainWindow::validateFile, fileEncoding_, true)
            && !ui->fileChangeBar->isHidden()) {
            dismissFileChange();
        }
    }
}

void MainWindow::on_actionFont_triggered()
{
    QFont oldFont = ui->textBrowser->font();

    QFontDialog dialog(this);
    dialog.setCurrentFont(oldFont);
    ConnectGuard cg(&dialog, &QFontDialog::currentFontChanged, [=](const QFont & font) {
        ui->textBrowser->setFont(font);
    });
    if (QDialog::DialogCode::Accepted == dialog.exec()) {
        config_.setFont(ui->textBrowser->font());
    } else {
        ui->textBrowser->setFont(oldFont);
    }
}

void MainWindow::on_actionZoomIn_triggered()
{
    ui->textBrowser->zoomIn();
}

void MainWindow::on_actionZoomOut_triggered()
{
    ui->textBrowser->zoomOut();
}

void MainWindow::on_actionRestoreDefaultZoom_triggered()
{
    ui->textBrowser->setFont(config_.font());
}

void MainWindow::on_actionAbout_triggered()
{
    AboutBox box(this);
    box.exec();
}

void MainWindow::on_actionLineHeight_triggered()
{
    LineHeightDialog dlg(this, this->config_);
    if (QDialog::Accepted == dlg.exec()) {
        int value = dlg.lineHeight();
        this->config_.setLineHeight(value);
        setTextBrowserLineHeight(ui->textBrowser, value);
    }
}

void MainWindow::on_actionWordWrap_triggered(bool enabled)
{
    config_.setWordWrap(enabled);
    ui->textBrowser->setLineWrapMode(enabled ? QTextEdit::WidgetWidth : QTextEdit::NoWrap);
}

void MainWindow::onActionLanguageTriggered()
{
    QAction * const action = qobject_cast<QAction *>(sender());
    Config::Language newLanguage;
    if (action == ui->actionLanguageEnglish) {
        newLanguage = Config::Language::English;
    } else if (action == ui->actionLanguageSimplifiedChinese) {
        newLanguage = Config::Language::SimplifiedChinese;
    } else {
        newLanguage = Config::Language::System;
    }
    if (config_.language() != newLanguage) {
        config_.setLanguage(newLanguage);
        setLanguage(newLanguage);
    }
}

void MainWindow::onAutoScrollingChanged(bool onOff, Viewer::Direction dir)
{
    this->autoScrolling_ = onOff;
    this->autoScrollDirection_ = dir;
    this->refreshStatusBarAutoScrollState();
}

void MainWindow::onActionRecentFile(int, const QString & filename)
{
    openFile(filename);
}

void MainWindow::changeEvent(QEvent * event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        ui->retranslateUi(this);
        refreshStatusBar();
        refreshStatusBarAutoScrollState();
    } else if (event->type() == QEvent::PaletteChange) {
        updateFileChangeBarStyle();
    }
}
