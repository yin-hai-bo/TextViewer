#ifndef RECENTDOCUMENT_H
#define RECENTDOCUMENT_H

#include <QString>

struct ReadingAnchor
{
    int position = -1;
    QString encoding;
    QString before;
    QString after;
};

struct RecentDocument
{
    QString path;
    ReadingAnchor anchor = {};
};

#endif // RECENTDOCUMENT_H
