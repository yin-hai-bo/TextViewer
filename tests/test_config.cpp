#include "config.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
    QVERIFY(config.recentFiles().isEmpty());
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
    config.setRecentFiles(paths);

    const Config reloaded(preferences, state);
    QCOMPARE(reloaded.windowGeometry(), geometry);
    QCOMPARE(reloaded.recentFiles(), paths);
    const auto object = readJson(state);
    QCOMPARE(object.value("windowGeometry").toString(), QString::fromLatin1(geometry.toBase64()));
    const auto records = object.value("recentDocuments").toArray();
    QCOMPARE(records.size(), paths.size());
    QCOMPARE(records.first().toObject(), QJsonObject({{"path", paths.first()}}));
    QVERIFY(!object.contains("font"));
    QVERIFY(!QFileInfo::exists(preferences));

    config.setRecentFiles({});
    const Config afterClear(preferences, state);
    QVERIFY(afterClear.recentFiles().isEmpty());
    QCOMPARE(afterClear.windowGeometry(), geometry);
    const auto cleared = readJson(state).value("recentDocuments");
    QVERIFY(cleared.isArray());
    QVERIFY(cleared.toArray().isEmpty());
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
    config.setRecentFiles({"C:/example.txt"});
    QCOMPARE(config.recentFiles(), QStringList{"C:/example.txt"});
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
