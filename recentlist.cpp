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

void RecentList::init(const QList<RecentDocument> & documents)
{
    Q_ASSERT(documents_.isEmpty());
    Q_ASSERT(actions_.isEmpty());

    documents_ = documents.mid(0, maxFiles_);
    while (actions_.size() < documents_.size()) {
        appendAction();
    }

    resetActions();
}

void RecentList::insertToFront(RecentDocument document)
{
    for (int index = 0; index < documents_.size(); ++index) {
        if (documents_.at(index).path == document.path) {
            documents_.removeAt(index);
            break;
        }
    }
    documents_.prepend(document);
    if (documents_.size() > maxFiles_) {
        documents_.removeLast();
    }
    if (actions_.size() < documents_.size()) {
        appendAction();
    }
    resetActions();
}

void RecentList::erase(int index)
{
    documents_.removeAt(index);
    auto * action = actions_.takeLast();
    QObject::disconnect(
        action, &QAction::triggered, &signalMapper_, qOverload<>(&QSignalMapper::map));
    signalMapper_.removeMappings(action);
    menu_.removeAction(action);
    action->deleteLater();
    if (documents_.isEmpty()) {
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
    const QString filename = documents_.at(index).path;
    recentFileSignalReceiver_.onActionRecentFile(index, filename);
}

QStringList RecentList::paths() const
{
    QStringList paths;
    for (const auto & document : documents_) {
        paths.append(document.path);
    }
    return paths;
}

ReadingAnchor RecentList::anchorForPath(const QString & path) const
{
    for (const auto & document : documents_) {
        if (document.path == path) {
            return document.anchor;
        }
    }
    return {};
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
    Q_ASSERT(actions_.size() == documents_.size());

    int index = 0;
    for (auto * action : actions_) {
        action->setText(makeActionName(documents_.at(index).path, index));
        signalMapper_.setMapping(action, index);
        ++index;
    }
}
