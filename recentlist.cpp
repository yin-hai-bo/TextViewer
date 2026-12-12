#include "recentlist.h"

#include <QtGlobal>

static QString makeActionName(const QString & filename, int index)
{
    return QString("%1 - %2").arg(index + 1).arg(filename);
}

static void removeMenuAction(QMenu & menu, QAction * action)
{
    if (action) {
        menu.removeAction(action);
        delete action;
    }
}

RecentList::RecentList(int maxFiles, IRecentFileSignalReceiver & receiver, QMenu & menu)
    : maxFiles_(maxFiles)
    , recentFileSignalReceiver_(receiver)
    , menu_(menu)
{
    QObject::connect(&signalMapper_, &QSignalMapper::mappedInt, this, &RecentList::onActionTriggered);
}

RecentList::~RecentList()
{
    removeMenuAction(menu_, separator_);
}

void RecentList::init(const QStringList & filenames)
{
    Q_ASSERT(filenames_.isEmpty());
    Q_ASSERT(actions_.isEmpty());

    filenames_ = filenames.mid(0, maxFiles_);
    while (actions_.size() < filenames_.size()) {
        appendAction();
    }

    resetActions();
}

void RecentList::insertToFront(const QString & filename)
{
    const auto index = filenames_.indexOf(filename);
    if (index >= 0) {
        filenames_.move(index, 0);
    } else {
        filenames_.prepend(filename);
        if (filenames_.size() > maxFiles_) {
            filenames_.removeLast();
        } else {
            appendAction();
        }
    }
    resetActions();
}

void RecentList::erase(int index)
{
    filenames_.removeAt(index);
    auto * action = actions_.takeLast();
    QObject::disconnect(
        action, &QAction::triggered, &signalMapper_, qOverload<>(&QSignalMapper::map));
    signalMapper_.removeMappings(action);
    menu_.removeAction(action);
    action->deleteLater();
    if (filenames_.isEmpty()) {
        removeMenuAction(menu_, separator_);
        separator_ = nullptr;
    }
    resetActions();
}

void RecentList::clear()
{
    while (!isEmpty()) {
        erase(0);
    }
}

void RecentList::onActionTriggered(int index) const
{
    const QString filename = filenames_.at(index);
    recentFileSignalReceiver_.onActionRecentFile(index, filename);
}

void RecentList::appendAction()
{
    if (!separator_) {
        separator_ = menu_.addSeparator();
    }
    auto * action = new QAction(this);
    menu_.addAction(action);
    actions_.append(action);
    QObject::connect(action, &QAction::triggered, &signalMapper_, qOverload<>(&QSignalMapper::map));
}

void RecentList::resetActions()
{
    Q_ASSERT(actions_.size() == filenames_.size());

    int index = 0;
    for (auto * action : actions_) {
        action->setText(makeActionName(filenames_[index], index));
        signalMapper_.setMapping(action, index);
        ++index;
    }
}
