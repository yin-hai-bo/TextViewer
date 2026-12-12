#include "viewer.h"

#include <QScrollBar>
#include <QSignalSpy>
#include <QtTest>

Q_DECLARE_METATYPE(Viewer::Direction)

class ViewerTest : public QObject
{
    Q_OBJECT

private slots:
    void middleClick_togglesAutoScroll();
    void readingAnchor_resolvesChangedText();
};

void ViewerTest::middleClick_togglesAutoScroll()
{
    qRegisterMetaType<Viewer::Direction>();

    Viewer viewer;
    viewer.resize(320, 240);
    viewer.setPlainText(QString(400, 'x'));
    viewer.documentOpened();
    viewer.show();
    QVERIFY(QTest::qWaitForWindowExposed(&viewer));

    QSignalSpy spy(&viewer, &Viewer::autoScrollStateChangeSignal);
    QVERIFY(spy.isValid());

    QPoint const center = viewer.viewport()->rect().center();

    QTest::mousePress(viewer.viewport(), Qt::MiddleButton, Qt::NoModifier, center);
    QTest::mouseRelease(viewer.viewport(), Qt::MiddleButton, Qt::NoModifier, center);

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    QCOMPARE(qvariant_cast<Viewer::Direction>(spy.at(0).at(1)), Viewer::Direction::None);
    QVERIFY(viewer.isAutoScrollState());

    QTest::mousePress(viewer.viewport(), Qt::MiddleButton, Qt::NoModifier, center);
    QTest::mouseRelease(viewer.viewport(), Qt::MiddleButton, Qt::NoModifier, center);

    QCOMPARE(spy.count(), 2);
    QCOMPARE(spy.at(1).at(0).toBool(), false);
    QCOMPARE(qvariant_cast<Viewer::Direction>(spy.at(1).at(1)), Viewer::Direction::None);
    QVERIFY(!viewer.isAutoScrollState());
}

void ViewerTest::readingAnchor_resolvesChangedText()
{
    Viewer viewer;
    viewer.resize(400, 240);
    viewer.show();
    const QString prefix = QString("header line\n").repeated(40);
    const QString body = "Only one passage contains the saved reading location.\n"
                         "The next line is part of the anchor context.\n";
    const QString tail = QString("trailing line\n").repeated(40);
    const QString original = prefix + body + tail;
    viewer.setPlainText(original);
    QTextCursor target(viewer.document());
    target.setPosition(prefix.size() + body.indexOf('\n') + 1);
    viewer.setTextCursor(target);
    auto * bar = viewer.verticalScrollBar();
    bar->setValue(bar->value() + viewer.cursorRect(target).top());
    const auto anchor = viewer.readingAnchor();
    QVERIFY(anchor.position > prefix.size());
    QVERIFY((anchor.before + anchor.after).contains(QChar::ParagraphSeparator));

    const QString inserted = QString("inserted line\n").repeated(10);
    viewer.setPlainText(inserted + original);
    QVERIFY(viewer.restoreReadingAnchor(anchor));
    target.setPosition(anchor.position + inserted.size());
    QVERIFY(qAbs(viewer.cursorRect(target).top()) <= 2);

    viewer.setPlainText(original.mid(inserted.size()));
    QVERIFY(viewer.restoreReadingAnchor(anchor));
    target.setPosition(anchor.position - inserted.size());
    QVERIFY(qAbs(viewer.cursorRect(target).top()) <= 2);

    viewer.setPlainText(inserted + original + original);
    QVERIFY(!viewer.restoreReadingAnchor(anchor));
    QCOMPARE(bar->value(), bar->minimum());

    viewer.setPlainText(prefix + tail);
    QVERIFY(!viewer.restoreReadingAnchor(anchor));
    QCOMPARE(bar->value(), bar->minimum());
}

QTEST_MAIN(ViewerTest)
#include "test_viewer.moc"
