#include "config.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

namespace {
QJsonObject readJson(const QString & path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}
}

class ConfigTest : public QObject
{
    Q_OBJECT

private slots:
    void missingFiles_useDefaults();
    void preferences_roundTripWithoutWritingLocalState();
    void localState_roundTripsWithoutWritingPreferences();
    void readingAnchor_survivesProcessRestart();
    void damagedFiles_arePreserved();
    void windowsPaths_useApplicationDirectory();
};

void ConfigTest::missingFiles_useDefaults()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString preferences = root.filePath("roaming/preferences.json");
    const QString state = root.filePath("local/state.json");
    const Config config(preferences, state);

    QCOMPARE(config.font(), QFont());
    QCOMPARE(config.theme(), Config::Theme::System);
    QCOMPARE(config.language(), Config::Language::System);
    QCOMPARE(config.lineHeight(), 100);
    QVERIFY(config.wordWrap());
    QVERIFY(config.windowGeometry().isEmpty());
    QVERIFY(config.recentDocuments().isEmpty());
    QVERIFY(!QFileInfo::exists(preferences));
    QVERIFY(!QFileInfo::exists(state));
}

void ConfigTest::preferences_roundTripWithoutWritingLocalState()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString preferences = root.filePath("roaming/preferences.json");
    const QString state = root.filePath("local/state.json");
    Config config(preferences, state);
    Config other(preferences, state);

    QFont font;
    font.setFamily(QStringLiteral("\u5b8b\u4f53"));
    font.setPointSize(16);
    font.setWeight(QFont::Bold);
    font.setStyle(QFont::StyleItalic);
    config.setFont(font);
    other.setTheme(Config::Theme::Dark);
    config.setLanguage(Config::Language::SimplifiedChinese);
    config.setLineHeight(135);
    config.setWordWrap(false);

    const Config reloaded(preferences, state);
    QCOMPARE(reloaded.font().family(), font.family());
    QCOMPARE(reloaded.font().pointSize(), font.pointSize());
    QCOMPARE(reloaded.font().weight(), font.weight());
    QCOMPARE(reloaded.font().style(), font.style());
    QCOMPARE(reloaded.theme(), Config::Theme::Dark);
    QCOMPARE(reloaded.language(), Config::Language::SimplifiedChinese);
    QCOMPARE(reloaded.lineHeight(), 135);
    QVERIFY(!reloaded.wordWrap());
    const auto object = readJson(preferences);
    QCOMPARE(object.value("theme").toString(), QString("dark"));
    QCOMPARE(object.value("language").toString(), QString("zh-CN"));
    QVERIFY(!object.contains("windowGeometry"));
    QVERIFY(!object.contains("recentDocuments"));
    QVERIFY(!QFileInfo::exists(state));
}

void ConfigTest::localState_roundTripsWithoutWritingPreferences()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString preferences = root.filePath("roaming/preferences.json");
    const QString state = root.filePath("local/state.json");
    Config config(preferences, state);
    const QByteArray geometry = QByteArray::fromHex("010203A0FF");
    QStringList paths;
    for (int i = 1; i <= 12; ++i) {
        paths.append(QStringLiteral("C:/\u6587\u6863/file-%1.txt").arg(i));
    }

    config.setWindowGeometry(geometry);
    QList<RecentDocument> documents;
    for (const auto & path : paths) {
        documents.append({path});
    }
    documents[1].anchor = {42, "UTF-8", "before", "after"};
    config.setRecentDocuments(documents);

    const Config reloaded(preferences, state);
    QCOMPARE(reloaded.windowGeometry(), geometry);
    const auto restored = reloaded.recentDocuments();
    QCOMPARE(restored.size(), paths.size());
    for (int i = 0; i < paths.size(); ++i) {
        QCOMPARE(restored.at(i).path, paths.at(i));
    }
    QCOMPARE(restored.at(0).anchor.position, -1);
    QCOMPARE(restored.at(1).anchor.position, 42);
    QCOMPARE(restored.at(1).anchor.encoding, QString("UTF-8"));
    QCOMPARE(restored.at(1).anchor.before, QString("before"));
    QCOMPARE(restored.at(1).anchor.after, QString("after"));
    const auto object = readJson(state);
    QCOMPARE(object.value("windowGeometry").toString(), QString::fromLatin1(geometry.toBase64()));
    const auto records = object.value("recentDocuments").toArray();
    QCOMPARE(records.size(), paths.size());
    QCOMPARE(records.first().toObject(), QJsonObject({{"path", paths.first()}}));
    QVERIFY(!object.contains("font"));
    QVERIFY(!QFileInfo::exists(preferences));

    config.setRecentDocuments({});
    const Config afterClear(preferences, state);
    QVERIFY(afterClear.recentDocuments().isEmpty());
    QCOMPARE(afterClear.windowGeometry(), geometry);
    const auto cleared = readJson(state).value("recentDocuments");
    QVERIFY(cleared.isArray());
    QVERIFY(cleared.toArray().isEmpty());
}

void ConfigTest::readingAnchor_survivesProcessRestart()
{
    const QByteArray childState = qgetenv("TEXTVIEWER_TEST_ANCHOR_STATE");
    if (!childState.isEmpty()) {
        const Config config(QString(), QString::fromUtf8(childState));
        const auto documents = config.recentDocuments();
        QCOMPARE(documents.size(), 1);
        QCOMPARE(documents.first().path, QString("C:/book.txt"));
        QCOMPARE(documents.first().anchor.position, 123);
        QCOMPARE(documents.first().anchor.encoding, QString("UTF-8"));
        QCOMPARE(documents.first().anchor.before, QString("before"));
        QCOMPARE(documents.first().anchor.after, QString("after"));
        return;
    }

    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString state = root.filePath("state.json");
    Config config(root.filePath("preferences.json"), state);
    config.setRecentDocuments({{"C:/book.txt", {123, "UTF-8", "before", "after"}}});

    const QString logPath = root.filePath("child.log");
    QProcess child;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("TEXTVIEWER_TEST_ANCHOR_STATE", state);
    child.setProcessEnvironment(environment);
    child.start(QCoreApplication::applicationFilePath(),
                {"-o", logPath + ",txt", "readingAnchor_survivesProcessRestart"});
    QVERIFY2(child.waitForFinished(10000), qPrintable(child.errorString()));
    QFile log(logPath);
    QVERIFY(log.open(QIODevice::ReadOnly));
    const auto output = log.readAll();
    QCOMPARE(child.exitStatus(), QProcess::NormalExit);
    QVERIFY2(child.exitCode() == 0, output.constData());
}

void ConfigTest::damagedFiles_arePreserved()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString preferences = root.filePath("preferences.json");
    const QString state = root.filePath("state.json");
    QFile invalid(preferences);
    QVERIFY(invalid.open(QIODevice::WriteOnly));
    const QByteArray malformed("{\"theme\":");
    QCOMPARE(invalid.write(malformed), malformed.size());
    invalid.close();

    Config config(preferences, state);
    QCOMPARE(config.theme(), Config::Theme::System);
    config.setTheme(Config::Theme::Dark);
    config.setRecentDocuments({{"C:/example.txt"}});
    QCOMPARE(config.recentDocuments().first().path, QString("C:/example.txt"));
    QVERIFY(invalid.open(QIODevice::ReadOnly));
    QCOMPARE(invalid.readAll(), malformed);
}

void ConfigTest::windowsPaths_useApplicationDirectory()
{
#ifdef Q_OS_WIN
    const auto previousOrganization = QCoreApplication::organizationName();
    const auto previousApplication = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName("yinhaibo");
    QCoreApplication::setApplicationName("text-viewer");
    const auto roaming = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const auto local = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const auto localRoot = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    QCoreApplication::setOrganizationName(previousOrganization);
    QCoreApplication::setApplicationName(previousApplication);

    const QString suffix = "/yinhaibo/text-viewer";
    QVERIFY2(roaming.endsWith(suffix), qPrintable(roaming));
    QCOMPARE(local, localRoot + suffix);
    QVERIFY(roaming != local);
    qInfo() << "Resolved roaming directory:" << roaming;
    qInfo() << "Resolved local directory:" << local;
#else
    QSKIP("Windows path layout");
#endif
}

QTEST_MAIN(ConfigTest)
#include "test_config.moc"
