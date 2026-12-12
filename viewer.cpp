#include "viewer.h"

#include <QAbstractTextDocumentLayout>
#include <QMouseEvent>
#include <QPixmap>
#include <QScrollBar>
#include <QtGlobal>

static constexpr int AUTO_SCROLL_THRESHOLD = 48;

Viewer::Viewer(QWidget * parent)
    : QTextBrowser(parent)
    , imgAnchor_(":/images/scroll-flag.png")
    , imgUp_(":/images/up.png")
    , imgDown_(":/images/down.png")
{}

static QString textRange(QTextDocument * document, int start, int end)
{
    QTextCursor cursor(document);
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    return cursor.selectedText();
}

ReadingAnchor Viewer::readingAnchor() const
{
    constexpr int CONTEXT_LENGTH = 32;
    auto * doc = document();
    const int position = cursorForPosition(QPoint(1, 1)).position();
    const int last = doc->characterCount() - 1;
    int start = qMax(0, position - CONTEXT_LENGTH);
    int end = position + qMin(CONTEXT_LENGTH, last - position);
    if (start > 0 && doc->characterAt(start).isLowSurrogate()) {
        --start;
    }
    if (end < last && doc->characterAt(end).isLowSurrogate()) {
        ++end;
    }
    return {position, QString(), textRange(doc, start, position), textRange(doc, position, end)};
}

static int resolveReadingPosition(QTextDocument * document, const ReadingAnchor & anchor)
{
    const auto context = anchor.before + anchor.after;
    const int last = document->characterCount() - 1;
    const int position = anchor.position;
    if (position < 0 || context.isEmpty()) {
        return -1;
    }
    if (position <= last && anchor.before.size() <= position
        && anchor.after.size() <= last - position
        && textRange(document, position - anchor.before.size(), position + anchor.after.size())
               == context) {
        return position;
    }

    const QString text = document->toRawText();
    const auto match = text.indexOf(context);
    if (match >= 0 && text.indexOf(context, match + 1) < 0) {
        return static_cast<int>(match + anchor.before.size());
    }
    return -1;
}

bool Viewer::restoreReadingAnchor(const ReadingAnchor & anchor)
{
    auto * doc = document();
    const int position = resolveReadingPosition(doc, anchor);
    auto * vertical = verticalScrollBar();
    auto * horizontal = horizontalScrollBar();
    if (position < 0) {
        vertical->setValue(vertical->minimum());
        horizontal->setValue(horizontal->minimum());
        return false;
    }

    doc->documentLayout()->documentSize();
    QTextCursor cursor(doc);
    cursor.setPosition(position);
    const QRect rect = cursorRect(cursor);
    vertical->setValue(vertical->value() + rect.top());
    if (lineWrapMode() == NoWrap && (rect.left() < 0 || rect.right() >= viewport()->width())) {
        horizontal->setValue(horizontal->value() + rect.left());
    }
    return true;
}

void Viewer::mousePressEvent(QMouseEvent * event)
{
    if (documentOpened_) {
        auto const button = event->button();
        if (Qt::MiddleButton == button) {
            mouseMiddleButtonDownPosition_ = event->pos();
        } else {
            stopAutoScroll();
        }
    }
    QTextBrowser::mousePressEvent(event);
}

void Viewer::mouseReleaseEvent(QMouseEvent * event)
{
    if (documentOpened_ && event->button() == Qt::MiddleButton) {
        auto delta = event->pos() - mouseMiddleButtonDownPosition_;
        auto distance = delta.x() * delta.x() + delta.y() * delta.y();
        if (distance <= 16) {
            if (isAutoScrollState()) {
                stopAutoScroll();
            } else {
                autoScrollAnchor_ = event->pos();
                autoScrollSpeed_ = 0;
                startAutoScroll();
            }
            this->repaint();
        }
    }
    QTextBrowser::mouseReleaseEvent(event);
}

int Viewer::calcAutoScrollSpeed(QPoint mouseCurrentPos)
{
    int delta = mouseCurrentPos.y() - autoScrollAnchor_.y();
    int absDelta = qAbs(delta);

    if (absDelta > AUTO_SCROLL_THRESHOLD) {
        absDelta -= AUTO_SCROLL_THRESHOLD;
        absDelta /= 15;
        if (absDelta < 50) {
            autoScrollSpeed_ = absDelta;
        } else {
            autoScrollSpeed_ = absDelta * absDelta;
        }
        if (delta < 0) {
            autoScrollSpeed_ = -autoScrollSpeed_;
        } else {
        }
    } else {
        autoScrollSpeed_ = 0;
    }

    return autoScrollSpeed_;
}

const QPixmap & Viewer::decideCursorInAutoScrolling() const
{
    if (autoScrollSpeed_ < 0) {
        return imgUp_;
    }
    return autoScrollSpeed_ > 0 ? imgDown_ : imgAnchor_;
}

static Viewer::Direction decideDirection(int autoScrollSpeed)
{
    if (autoScrollSpeed < 0) {
        return Viewer::Direction::Down;
    }
    return autoScrollSpeed > 0 ? Viewer::Direction::Up : Viewer::Direction::None;
}

void Viewer::mouseMoveEvent(QMouseEvent * event)
{
    QTextBrowser::mouseMoveEvent(event);
    if (isAutoScrollState()) {
        calcAutoScrollSpeed(event->pos());
        auto & expectedCursor = decideCursorInAutoScrolling();
        if (&expectedCursor != currentCursor_) {
            changeCursor(expectedCursor);
            emit autoScrollStateChangeSignal(true, decideDirection(autoScrollSpeed_));
        }
    }
}

void Viewer::onTimerTriggered()
{
    auto const bar = this->verticalScrollBar();
    bar->setValue(bar->value() + autoScrollSpeed_);
}

void Viewer::startAutoScroll()
{
    Q_ASSERT(!timer_);
    timer_.reset(new QTimer());
    timer_.connect(&QTimer::timeout, this, &Viewer::onTimerTriggered);
    timer_->start(50);

    changeCursor(imgAnchor_);

    emit autoScrollStateChangeSignal(true, Direction::None);
}

void Viewer::stopAutoScroll()
{
    timer_.reset();
    this->viewport()->setCursor(Qt::ArrowCursor);
    emit autoScrollStateChangeSignal(false, Direction::None);
}

void Viewer::changeCursor(const QPixmap & pixmap)
{
    this->viewport()->setCursor(QCursor(pixmap, pixmap.width() / 2, pixmap.height() / 2));
    currentCursor_ = &pixmap;
}
