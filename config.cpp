#include "config.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>

#include <optional>

namespace {
constexpr char FONT[] = "font";
constexpr char FAMILY[] = "family";
constexpr char POINT_SIZE[] = "pointSize";
constexpr char STYLE[] = "style";
constexpr char WEIGHT[] = "weight";
constexpr char GEOMETRY[] = "windowGeometry";
constexpr char RECENT_DOCUMENTS[] = "recentDocuments";
constexpr char LINE_HEIGHT[] = "lineHeight";
constexpr char WORD_WRAP[] = "wordWrap";
constexpr char LANGUAGE[] = "language";
constexpr char THEME[] = "theme";
constexpr char STATE_KEY[] = "TextViewer recent documents";
constexpr char STATE_MARKER[] = "TV1:";

void xorStateBytes(QByteArray & bytes)
{
    constexpr auto KEY_SIZE = sizeof(STATE_KEY) - 1;
    std::size_t index = 0;
    for (char & byte : bytes) {
        byte ^= STATE_KEY[index++ % KEY_SIZE];
    }
}

QString encryptStateText(const QString & text)
{
    QByteArray bytes = STATE_MARKER;
    bytes += text.toUtf8();
    xorStateBytes(bytes);
    return QString::fromLatin1(bytes.toBase64());
}

std::optional<QString> decryptStateText(const QJsonValue & value)
{
    const auto encoded = value.toString().toLatin1();
    auto bytes = QByteArray::fromBase64(encoded);
    if (bytes.toBase64() != encoded) {
        return std::nullopt;
    }
    xorStateBytes(bytes);
    if (!bytes.startsWith(STATE_MARKER)) {
        return std::nullopt;
    }
    const auto text = QString::fromUtf8(bytes.constData(), bytes.size());
    if (text.toUtf8() != bytes) {
        return std::nullopt;
    }
    return text.mid(sizeof(STATE_MARKER) - 1);
}

bool readObject(const QString & path, QJsonObject & object)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (!file.exists()) {
            return true;
        }
        qWarning() << "Could not open settings:" << path << file.errorString();
        return false;
    }

    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        qWarning() << "Could not read settings:" << path << file.errorString();
        return false;
    }

    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    if (!document.isObject()) {
        qWarning() << "Invalid JSON settings:" << path
                   << (error.error == QJsonParseError::NoError
                           ? QStringLiteral("Expected an object") : error.errorString());
        return false;
    }
    object = document.object();
    return true;
}

QJsonValue readValue(const QString & path, const QString & key)
{
    QJsonObject object;
    readObject(path, object);
    return object.value(key);
}

void writeValue(const QString & path, const QString & key, const QJsonValue & value)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        qWarning() << "Could not create settings directory for:" << path;
        return;
    }

    QLockFile lock(path + ".lock");
    if (!lock.tryLock(1000)) {
        qWarning() << "Could not lock settings:" << path;
        return;
    }

    QJsonObject object;
    if (!readObject(path, object)) {
        return;
    }

    object.insert(key, value);
    const auto bytes = QJsonDocument(object).toJson();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        qWarning() << "Could not save settings:" << path << file.errorString();
    }
}
}

Config::Config(const QString & preferencesPath, const QString & statePath)
    : preferencesPath_(preferencesPath)
    , statePath_(statePath)
{}

void Config::setFont(const QFont & font)
{
    writeValue(preferencesPath_, FONT, QJsonObject{
        {FAMILY, font.family()},
        {POINT_SIZE, font.pointSize()},
        {STYLE, static_cast<int>(font.style())},
        {WEIGHT, static_cast<int>(font.weight())},
    });
}

QFont Config::font() const
{
    const auto saved = readValue(preferencesPath_, FONT).toObject();
    QFont font;
    if (!saved.isEmpty()) {
        font.setFamily(saved.value(FAMILY).toString(font.family()));
        font.setPointSize(saved.value(POINT_SIZE).toInt(font.pointSize()));
        font.setStyle(static_cast<QFont::Style>(saved.value(STYLE).toInt(font.style())));
        font.setWeight(static_cast<QFont::Weight>(saved.value(WEIGHT).toInt(font.weight())));
    }
    return font;
}

void Config::setWindowGeometry(const QByteArray & geometry)
{
    writeValue(statePath_, GEOMETRY, QString::fromLatin1(geometry.toBase64()));
}

QByteArray Config::windowGeometry() const
{
    return QByteArray::fromBase64(readValue(statePath_, GEOMETRY).toString().toLatin1());
}

void Config::setRecentDocuments(const QList<RecentDocument> & documents)
{
    QJsonArray records;
    for (const auto & document : documents) {
        QJsonObject record{{"path", encryptStateText(document.path)}};
        const auto & anchor = document.anchor;
        if (anchor.position >= 0) {
            record.insert("anchor", QJsonObject{
                {"position", anchor.position},
                {"encoding", anchor.encoding},
                {"before", encryptStateText(anchor.before)},
                {"after", encryptStateText(anchor.after)},
            });
        }
        records.append(record);
    }
    writeValue(statePath_, RECENT_DOCUMENTS, records);
}

QList<RecentDocument> Config::recentDocuments() const
{
    const auto records = readValue(statePath_, RECENT_DOCUMENTS).toArray();
    QList<RecentDocument> documents;
    for (const auto & entry : records) {
        const auto record = entry.toObject();
        const auto path = decryptStateText(record.value("path"));
        if (!path || path->isEmpty()) {
            continue;
        }
        RecentDocument document{*path};
        const auto anchor = record.value("anchor").toObject();
        const int position = anchor.value("position").toInt(-1);
        if (position >= 0) {
            const auto before = decryptStateText(anchor.value("before"));
            const auto after = decryptStateText(anchor.value("after"));
            if (before && after) {
                document.anchor = {position, anchor.value("encoding").toString(), *before, *after};
            }
        }
        documents.append(document);
    }
    return documents;
}

int Config::lineHeight() const
{
    return readValue(preferencesPath_, LINE_HEIGHT).toInt(100);
}

void Config::setLineHeight(int value)
{
    writeValue(preferencesPath_, LINE_HEIGHT, value);
}

bool Config::wordWrap() const
{
    return readValue(preferencesPath_, WORD_WRAP).toBool(true);
}

void Config::setWordWrap(bool enabled)
{
    writeValue(preferencesPath_, WORD_WRAP, enabled);
}

Config::Language Config::language() const
{
    const auto value = readValue(preferencesPath_, LANGUAGE).toString();
    if (value == "en") {
        return Language::English;
    }
    if (value == "zh-CN") {
        return Language::SimplifiedChinese;
    }
    return Language::System;
}

void Config::setLanguage(Language language)
{
    QString value = "system";
    if (language == Language::English) {
        value = "en";
    } else if (language == Language::SimplifiedChinese) {
        value = "zh-CN";
    }
    writeValue(preferencesPath_, LANGUAGE, value);
}

Config::Theme Config::theme() const
{
    const auto value = readValue(preferencesPath_, THEME).toString();
    if (value == "light") {
        return Theme::Light;
    }
    if (value == "dark") {
        return Theme::Dark;
    }
    return Theme::System;
}

void Config::setTheme(Theme theme)
{
    QString value = "system";
    if (theme == Theme::Light) {
        value = "light";
    } else if (theme == Theme::Dark) {
        value = "dark";
    }
    writeValue(preferencesPath_, THEME, value);
}
