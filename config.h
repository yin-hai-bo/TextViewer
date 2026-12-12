#ifndef CONFIG_H
#define CONFIG_H

#include "recentdocument.h"

#include <QByteArray>
#include <QFont>
#include <QList>
#include <QString>

class Config
{
public:
    enum class Language { System, English, SimplifiedChinese };
    enum class Theme { System, Light, Dark };

    Config(const QString & preferencesPath, const QString & statePath);

    void setFont(const QFont & font);
    QFont font() const;

    void setWindowGeometry(const QByteArray & geometry);
    QByteArray windowGeometry() const;

    void setRecentDocuments(const QList<RecentDocument> & documents);
    QList<RecentDocument> recentDocuments() const;

    int lineHeight() const;
    void setLineHeight(int value);
    bool wordWrap() const;
    void setWordWrap(bool enabled);

    Language language() const;
    void setLanguage(Language language);

    Theme theme() const;
    void setTheme(Theme theme);

private:
    QString preferencesPath_;
    QString statePath_;
};

#endif // CONFIG_H
