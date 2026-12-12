#ifndef RECENTLIST_H
#define RECENTLIST_H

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

    using filename_it = QStringList::const_iterator;

    RecentList(int maxFiles, IRecentFileSignalReceiver & receiver, QMenu & menu);
    RecentList(const RecentList &) = delete;
    RecentList & operator=(const RecentList &) = delete;
    ~RecentList();

    void init(const QStringList & filenames);
    void insertToFront(const QString & filename);
    void erase(int index);
    void clear();

    bool isEmpty() const { return filenames_.isEmpty(); }
    filename_it cbegin() const { return filenames_.cbegin(); }
    filename_it cend() const { return filenames_.cend(); }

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
    QStringList filenames_;
    QList<QAction *> actions_;
};

#endif // RECENTLIST_H
