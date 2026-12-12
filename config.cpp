#include "config.h"

#include <QSettings>

static const char KEY_FONT[] = "font";
static const char KEY_FAMILY[] = "family";
static const char KEY_POINTSIZE[] = "pointSize";
static const char KEY_STYLE[] = "style";
static const char KEY_WEIGHT[] = "weight";

static const char KEY_WINDOW_STATE[] = "windowState";
static const char KEY_GEOMETRY[] = "geometry";

static const char GROUP_VIEW[] = "view";
static const char KEY_LINE_HEIGHT[] = "lineHeight";
static const char KEY_WORD_WRAP[] = "wordWrap";

const char Config::KEY_RECENT_FILES[] = "recentFiles";

static const char KEY_LANGUAGE[] = "language";
static const char KEY_THEME[] = "theme";

static const QVariant EMPTY_STR(QString(""));

class FontConfig
{
public:
    static void save(QSettings & settings, const QFont & font)
    {
        SettingsGroupGuard sgg(settings, KEY_FONT);
        settings.setValue(KEY_FAMILY, font.family());
        settings.setValue(KEY_POINTSIZE, font.pointSize());
        settings.setValue(KEY_STYLE, font.style());
        settings.setValue(KEY_WEIGHT, font.weight());
    }

    static QFont load(QSettings & settings)
    {
        QFont result;
        SettingsGroupGuard sgg(settings, KEY_FONT);
        result.setFamily(settings.value(KEY_FAMILY, result.family()).toString());
        result.setPointSize(settings.value(KEY_POINTSIZE, result.pointSize()).toInt());
        result.setStyle((QFont::Style) settings.value(KEY_STYLE, (int) result.style()).toInt());
        result.setWeight((QFont::Weight) settings.value(KEY_WEIGHT, (int) result.weight()).toInt());
        return result;
    }
};

Config::Config(const QString & organization, const QString & application)
    : settings_(organization, application)
{}

Config::Config(QSettings::Format format,
               QSettings::Scope scope,
               const QString & organization,
               const QString & application)
    : settings_(format, scope, organization, application)
{}

void Config::setFont(const QFont & font)
{
    FontConfig::save(settings_, font);
}

QFont Config::font()
{
    return FontConfig::load(settings_);
}

void Config::setWindowGeometry(const QByteArray & geometry)
{
    SettingsGroupGuard sgg(settings_, KEY_WINDOW_STATE);
    settings_.setValue(KEY_GEOMETRY, geometry);
}

QByteArray Config::windowGeometry()
{
    SettingsGroupGuard sgg(settings_, KEY_WINDOW_STATE);
    return settings_.value(KEY_GEOMETRY).toByteArray();
}

QStringList Config::recentFiles()
{
    SettingsGroupGuard sgg(settings_, KEY_RECENT_FILES);

    auto keys = settings_.childKeys();
    if (keys.empty()) {
        return QStringList();
    }

    keys.sort();
    QStringList list;
    list.reserve(keys.size());

    for (const auto & key : keys) {
        list.push_back(settings_.value(key, EMPTY_STR).toString());
    }

    return list;
}

int Config::lineHeight()
{
    SettingsGroupGuard sgg(settings_, GROUP_VIEW);
    return settings_.value(KEY_LINE_HEIGHT, 100).toInt();
}

void Config::setLineHeight(int value)
{
    SettingsGroupGuard sgg(settings_, GROUP_VIEW);
    settings_.setValue(KEY_LINE_HEIGHT, value);
}

bool Config::wordWrap()
{
    SettingsGroupGuard sgg(settings_, GROUP_VIEW);
    return settings_.value(KEY_WORD_WRAP, true).toBool();
}

void Config::setWordWrap(bool enabled)
{
    SettingsGroupGuard sgg(settings_, GROUP_VIEW);
    settings_.setValue(KEY_WORD_WRAP, enabled);
}

class LanguageName
{
private:
    struct Mapping
    {
        const Config::Language language;
        const char * name;
    };
    static constexpr Mapping MAPPING[] = {
        {Config::Language::System, "System"},
        {Config::Language::English, "English"},
        {Config::Language::SimplifiedChinese, "Simplified Chinese"},
    };

public:
    static const char * toString(Config::Language language)
    {
        for (const Mapping & entry : MAPPING) {
            if (entry.language == language) {
                return entry.name;
            }
        }
        return "";
    }

    static Config::Language toLanguage(const QString & name)
    {
        for (const Mapping & entry : MAPPING) {
            if (name.compare(entry.name, Qt::CaseInsensitive) == 0) {
                return entry.language;
            }
        }
        return Config::Language::System;
    }
};

Config::Language Config::language()
{
    auto const value = settings_.value(KEY_LANGUAGE, EMPTY_STR).toString();
    return LanguageName::toLanguage(value);
}

void Config::setLanguage(Language language)
{
    auto const s = LanguageName::toString(language);
    settings_.setValue(KEY_LANGUAGE, s);
}

Config::Theme Config::theme()
{
    const auto theme = static_cast<Theme>(settings_.value(KEY_THEME).toInt());
    switch (theme) {
    case Theme::Light:
    case Theme::Dark:
        return theme;
    default:
        return Theme::System;
    }
}

void Config::setTheme(Theme theme)
{
    settings_.setValue(KEY_THEME, static_cast<int>(theme));
}
