#ifndef RECENTLIST_H
#define RECENTLIST_H

#include "recentdocument.h"

#include <QAction>
#include <QList>
#include <QMenu>
#include <QSignalMapper>
#include <QStringList>

class RecentList : public QObject
{
public:
    struct IRecentFileSignalReceiver
    {
        virtual void onActionRecentFile(int index, const QString & filename) = 0;
    };

    RecentList(int maxFiles, IRecentFileSignalReceiver & receiver, QMenu & menu);
    RecentList(const RecentList &) = delete;
    RecentList & operator=(const RecentList &) = delete;
    ~RecentList();

    void init(const QList<RecentDocument> & documents);
    void insertToFront(RecentDocument document);
    void erase(int index);
    void clear();

    bool isEmpty() const { return documents_.isEmpty(); }
    const QList<RecentDocument> & documents() const { return documents_; }
    QStringList paths() const;
    ReadingAnchor anchorForPath(const QString & path) const;

private slots:
    void onActionTriggered(int index) const;

private:
    void appendAction();
    void resetActions();

    const int maxFiles_;
    IRecentFileSignalReceiver & recentFileSignalReceiver_;
    QMenu & menu_;
    QAction * separator_ = nullptr;

    QSignalMapper signalMapper_;
    QList<RecentDocument> documents_;
    QList<QAction *> actions_;
};

#endif // RECENTLIST_H
