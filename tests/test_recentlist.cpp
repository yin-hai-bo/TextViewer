#include "recentlist.h"

#include <QPointer>
#include <QtTest>

class FakeRecentFileReceiver : public RecentList::IRecentFileSignalReceiver
{
public:
    int index = -1;
    QString filename;

    void onActionRecentFile(int newIndex, const QString & newFilename) override
    {
        index = newIndex;
        filename = newFilename;
    }
};

class RecentListTest : public QObject
{
    Q_OBJECT

private slots:
    void insertToFront_reordersExistingEntries();
    void triggeringAction_reportsMappedEntry();
    void menuActions_followRecentListLifetime();

private:
    static QList<QAction *> recentActions(const QMenu & menu);
};

QList<QAction *> RecentListTest::recentActions(const QMenu & menu)
{
    QList<QAction *> result;
    for (QAction * action : menu.actions()) {
        if (!action->isSeparator()) {
            result.push_back(action);
        }
    }
    return result;
}

void RecentListTest::insertToFront_reordersExistingEntries()
{
    QMenu menu;
    FakeRecentFileReceiver receiver;
    RecentList list(12, receiver, menu);

    list.init({{"a.txt"}, {"b.txt"}, {"c.txt"}});
    list.insertToFront({"b.txt", {20, "UTF-8", "before", "after"}});

    QCOMPARE(list.paths(), QStringList({"b.txt", "a.txt", "c.txt"}));
    QCOMPARE(list.anchorForPath("b.txt").position, 20);
}

void RecentListTest::triggeringAction_reportsMappedEntry()
{
    QMenu menu;
    FakeRecentFileReceiver receiver;
    RecentList list(12, receiver, menu);

    list.init({{"alpha.txt"}, {"beta.txt"}, {"gamma.txt"}});

    QList<QAction *> actions = recentActions(menu);
    QCOMPARE(actions.size(), 3);

    actions.at(1)->trigger();

    QCOMPARE(receiver.index, 1);
    QCOMPARE(receiver.filename, QString("beta.txt"));
}

void RecentListTest::menuActions_followRecentListLifetime()
{
    QMenu menu;
    auto * originalAction = menu.addAction("Original action");
    FakeRecentFileReceiver receiver;
    QPointer<QAction> remainingAction;
    {
        RecentList list(2, receiver, menu);
        list.init({{"first.txt"}, {"second.txt", {30, "UTF-8", "before", "after"}}, {"third.txt"}});
        QCOMPARE(menu.actions().size(), 4);

        list.insertToFront({"new.txt"});
        QCOMPARE(menu.actions().size(), 4);
        QCOMPARE(list.anchorForPath("second.txt").position, -1);
        list.erase(0);
        QCOMPARE(menu.actions().size(), 3);

        remainingAction = menu.actions().last();
        remainingAction->trigger();
        QCOMPARE(receiver.index, 0);
        QCOMPARE(receiver.filename, QString("first.txt"));
    }

    QVERIFY(remainingAction.isNull());
    QCOMPARE(menu.actions(), QList<QAction *>{originalAction});
}

QTEST_MAIN(RecentListTest)
#include "test_recentlist.moc"
