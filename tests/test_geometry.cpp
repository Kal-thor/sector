#include "geometry.h"
#include <QtTest>
#include <limits>

using namespace Fences::Geometry;

class GeometryTest : public QObject {
    Q_OBJECT
private slots:
    void handle_data()
    {
        QTest::addColumn<QString>("edge"); QTest::addColumn<QSize>("size");
        QTest::addColumn<int>("thickness"); QTest::addColumn<int>("length"); QTest::addColumn<QRect>("expected");
        const QSize s(100, 80);
        for (const auto &edge : {"left", "right", "top", "bottom"}) {
            const QString e = QString::fromLatin1(edge);
            const QRect full = e == "left" ? QRect(0, 0, 10, 80) : e == "right" ? QRect(90, 0, 10, 80)
                               : e == "top" ? QRect(0, 0, 100, 10) : QRect(0, 70, 100, 10);
            const QRect shortHandle = e == "left" ? QRect(0, 25, 10, 30) : e == "right" ? QRect(90, 25, 10, 30)
                                      : e == "top" ? QRect(35, 0, 30, 10) : QRect(35, 70, 30, 10);
            const QRect thin = e == "left" ? QRect(0, 0, 1, 80) : e == "right" ? QRect(99, 0, 1, 80)
                               : e == "top" ? QRect(0, 0, 100, 1) : QRect(0, 79, 100, 1);
            QTest::newRow(qPrintable(e + "-full-side")) << e << s << 10 << 0 << full;
            QTest::newRow(qPrintable(e + "-short-centered")) << e << s << 10 << 30 << shortHandle;
            QTest::newRow(qPrintable(e + "-long-clamped")) << e << s << 10 << 500 << full;
            QTest::newRow(qPrintable(e + "-negative-length-full")) << e << s << 10 << -20 << full;
            QTest::newRow(qPrintable(e + "-thick-clamped")) << e << s << 500 << 0 << QRect(0, 0, 100, 80);
            QTest::newRow(qPrintable(e + "-zero-thickness")) << e << s << 0 << 0 << thin;
            QTest::newRow(qPrintable(e + "-negative-thickness")) << e << s << -10 << 0 << thin;
            QTest::newRow(qPrintable(e + "-zero-width")) << e << QSize(0, 80) << 10 << 30 << QRect();
            QTest::newRow(qPrintable(e + "-zero-height")) << e << QSize(100, 0) << 10 << 30 << QRect();
        }
        QTest::newRow("odd-center-round-down") << QString("top") << QSize(100, 80) << 10 << 31 << QRect(34, 0, 31, 10);
        QTest::newRow("single-pixel") << QString("bottom") << QSize(1, 1) << 50 << 50 << QRect(0, 0, 1, 1);
        QTest::newRow("none") << QString("none") << s << 10 << 0 << QRect();
        QTest::newRow("unknown") << QString("unknown") << s << 10 << 0 << QRect();
        QTest::newRow("invalid-size") << QString("left") << QSize(-1, 80) << 10 << 30 << QRect();
    }
    void handle()
    {
        QFETCH(QString, edge); QFETCH(QSize, size); QFETCH(int, thickness); QFETCH(int, length); QFETCH(QRect, expected);
        QCOMPARE(Fences::Geometry::handle(edge, size, thickness, length), expected);
    }
    void visibleBody_data()
    {
        QTest::addColumn<QString>("edge"); QTest::addColumn<QSize>("size");
        QTest::addColumn<double>("progress"); QTest::addColumn<int>("thickness"); QTest::addColumn<QRect>("expected");
        const QSize s(100, 80);
        for (const auto &edge : {"left", "right", "top", "bottom"}) {
            const QString e = QString::fromLatin1(edge);
            const QRect strip = e == "left" ? QRect(0, 0, 10, 80) : e == "right" ? QRect(90, 0, 10, 80)
                                : e == "top" ? QRect(0, 0, 100, 10) : QRect(0, 70, 100, 10);
            const QRect half = e == "left" ? QRect(0, 0, 55, 80) : e == "right" ? QRect(45, 0, 55, 80)
                               : e == "top" ? QRect(0, 0, 100, 45) : QRect(0, 35, 100, 45);
            QTest::newRow(qPrintable(e + "-collapsed")) << e << s << 0.0 << 10 << strip;
            QTest::newRow(qPrintable(e + "-half")) << e << s << 0.5 << 10 << half;
            QTest::newRow(qPrintable(e + "-shown")) << e << s << 1.0 << 10 << QRect(0, 0, 100, 80);
            QTest::newRow(qPrintable(e + "-negative-progress")) << e << s << -0.5 << 10 << strip;
            QTest::newRow(qPrintable(e + "-excess-progress")) << e << s << 2.0 << 10 << QRect(0, 0, 100, 80);
            QTest::newRow(qPrintable(e + "-excess-thickness")) << e << s << 0.0 << 500 << QRect(0, 0, 100, 80);
            QTest::newRow(qPrintable(e + "-zero-width")) << e << QSize(0, 80) << 0.5 << 10 << QRect();
            QTest::newRow(qPrintable(e + "-zero-height")) << e << QSize(100, 0) << 0.5 << 10 << QRect();
        }
        QTest::newRow("nan-collapses") << QString("left") << s << std::numeric_limits<double>::quiet_NaN() << 10 << QRect(0, 0, 10, 80);
        QTest::newRow("positive-infinity-shows") << QString("right") << s << std::numeric_limits<double>::infinity() << 10 << QRect(0, 0, 100, 80);
        QTest::newRow("negative-infinity-collapses") << QString("bottom") << s << -std::numeric_limits<double>::infinity() << 10 << QRect(0, 70, 100, 10);
        QTest::newRow("round-nearest") << QString("right") << QSize(10, 8) << 0.5 << 1 << QRect(4, 0, 6, 8);
        QTest::newRow("zero-thickness") << QString("left") << s << 0.0 << 0 << QRect(0, 0, 1, 80);
        QTest::newRow("negative-thickness") << QString("bottom") << s << 0.0 << -10 << QRect(0, 79, 100, 1);
        QTest::newRow("none") << QString("none") << s << 0.0 << 10 << QRect(0, 0, 100, 80);
        QTest::newRow("unknown") << QString("unknown") << s << 0.0 << 10 << QRect(0, 0, 100, 80);
        QTest::newRow("invalid-size") << QString("left") << QSize(-1, 80) << 0.5 << 10 << QRect();
    }
    void visibleBody()
    {
        QFETCH(QString, edge); QFETCH(QSize, size); QFETCH(double, progress); QFETCH(int, thickness); QFETCH(QRect, expected);
        QCOMPARE(Fences::Geometry::visibleBody(edge, size, progress, thickness), expected);
    }
    void docked_data()
    {
        QTest::addColumn<QRect>("rect"); QTest::addColumn<QString>("edge");
        QTest::addColumn<QSize>("area"); QTest::addColumn<QMargins>("clearance"); QTest::addColumn<QRect>("expected");
        const QRect r(30, 20, 20, 30); const QSize a(100, 80); const QMargins m(5, 6, 7, 8);
        QTest::newRow("left") << r << QString("left") << a << m << QRect(5, 20, 20, 30);
        QTest::newRow("right") << r << QString("right") << a << m << QRect(73, 20, 20, 30);
        QTest::newRow("top") << r << QString("top") << a << m << QRect(30, 6, 20, 30);
        QTest::newRow("bottom") << r << QString("bottom") << a << m << QRect(30, 42, 20, 30);
        QTest::newRow("none") << QRect(-5, 70, 20, 30) << QString("none") << a << m << QRect(0, 50, 20, 30);
        QTest::newRow("unknown") << r << QString("unknown") << a << m << r;
        for (const auto &edge : {"left", "right", "top", "bottom"}) {
            const QString e = QString::fromLatin1(edge);
            QTest::newRow(qPrintable(e + "-oversized")) << QRect(-50, -40, 200, 160) << e << a << m << QRect(0, 0, 100, 80);
            QTest::newRow(qPrintable(e + "-zero-area")) << r << e << QSize(0, 80) << m << QRect();
            QTest::newRow(qPrintable(e + "-zero-height")) << r << e << QSize(100, 0) << m << QRect();
        }
        const QMargins huge(1000, 1000, 1000, 1000);
        QTest::newRow("huge-left") << r << QString("left") << a << huge << QRect(80, 20, 20, 30);
        QTest::newRow("huge-right") << r << QString("right") << a << huge << QRect(0, 20, 20, 30);
        QTest::newRow("huge-top") << r << QString("top") << a << huge << QRect(30, 50, 20, 30);
        QTest::newRow("huge-bottom") << r << QString("bottom") << a << huge << QRect(30, 0, 20, 30);
        QTest::newRow("negative-clearance") << r << QString("right") << a << QMargins(-5, -5, -5, -5) << QRect(80, 20, 20, 30);
        QTest::newRow("negative-position") << QRect(-50, -40, 20, 30) << QString("left") << a << m << QRect(5, 0, 20, 30);
        QTest::newRow("empty-rect") << QRect(20, 30, 0, 30) << QString("left") << a << m << QRect();
    }
    void docked()
    {
        QFETCH(QRect, rect); QFETCH(QString, edge); QFETCH(QSize, area); QFETCH(QMargins, clearance); QFETCH(QRect, expected);
        QCOMPARE(Fences::Geometry::docked(rect, edge, area, clearance), expected);
    }
    void clamped_data()
    {
        QTest::addColumn<QRect>("rect"); QTest::addColumn<QSize>("area"); QTest::addColumn<QRect>("expected");
        QTest::newRow("inside") << QRect(10, 20, 30, 40) << QSize(100, 80) << QRect(10, 20, 30, 40);
        QTest::newRow("negative") << QRect(-10, -20, 30, 40) << QSize(100, 80) << QRect(0, 0, 30, 40);
        QTest::newRow("past-bottom-right") << QRect(90, 70, 30, 40) << QSize(100, 80) << QRect(70, 40, 30, 40);
        QTest::newRow("oversized") << QRect(-20, 30, 150, 120) << QSize(100, 80) << QRect(0, 0, 100, 80);
        QTest::newRow("wide-only") << QRect(5, 10, 150, 20) << QSize(100, 80) << QRect(0, 10, 100, 20);
        QTest::newRow("zero-width") << QRect(1, 2, 30, 40) << QSize(0, 80) << QRect();
        QTest::newRow("zero-height") << QRect(1, 2, 30, 40) << QSize(100, 0) << QRect();
        QTest::newRow("invalid-area") << QRect(1, 2, 30, 40) << QSize(-1, 80) << QRect();
        QTest::newRow("empty-rect") << QRect(5, 5, 0, 20) << QSize(100, 80) << QRect();
        QTest::newRow("invalid-rect") << QRect(5, 5, -1, 20) << QSize(100, 80) << QRect();
    }
    void clamped()
    {
        QFETCH(QRect, rect); QFETCH(QSize, area); QFETCH(QRect, expected);
        QCOMPARE(Fences::Geometry::clamped(rect, area), expected);
    }
    void nearestEdge_data()
    {
        QTest::addColumn<QRect>("rect");
        QTest::addColumn<QSize>("area");
        QTest::addColumn<int>("threshold");
        QTest::addColumn<QString>("expected");
        const QSize a(100, 80);
        QTest::newRow("left-exact") << QRect(5, 20, 20, 20) << a << 5 << QString("left");
        QTest::newRow("right-exact") << QRect(75, 20, 20, 20) << a << 5 << QString("right");
        QTest::newRow("top-exact") << QRect(30, 5, 20, 20) << a << 5 << QString("top");
        QTest::newRow("bottom-exact") << QRect(30, 55, 20, 20) << a << 5 << QString("bottom");
        QTest::newRow("outside-threshold") << QRect(6, 20, 20, 20) << a << 5 << QString("none");
        QTest::newRow("flush-zero") << QRect(80, 20, 20, 20) << a << 0 << QString("right");
        QTest::newRow("negative-position") << QRect(-5, 20, 20, 20) << a << 5 << QString("left");
        QTest::newRow("far-negative") << QRect(-30, 20, 20, 20) << a << 5 << QString("none");
        QTest::newRow("left-top-tie") << QRect(5, 5, 20, 20) << a << 5 << QString("left");
        QTest::newRow("right-top-tie") << QRect(75, 5, 20, 20) << a << 5 << QString("right");
        QTest::newRow("top-bottom-tie") << QRect(40, 30, 20, 20) << a << 30 << QString("top");
        QTest::newRow("all-tie") << QRect(10, 10, 80, 60) << a << 10 << QString("left");
        QTest::newRow("nearest-not-first") << QRect(8, 2, 20, 20) << a << 10 << QString("top");
        QTest::newRow("oversized") << QRect(-10, -10, 120, 100) << a << 10 << QString("left");
        QTest::newRow("negative-threshold") << QRect(0, 0, 20, 20) << a << -1 << QString("none");
        QTest::newRow("zero-area") << QRect(0, 0, 20, 20) << QSize(0, 80) << 10 << QString("none");
        QTest::newRow("empty-rect") << QRect(0, 0, 0, 20) << a << 10 << QString("none");
    }
    void nearestEdge()
    {
        QFETCH(QRect, rect); QFETCH(QSize, area); QFETCH(int, threshold); QFETCH(QString, expected);
        QCOMPARE(Fences::Geometry::nearestEdge(rect, area, threshold), expected);
    }
    void snapToNeighbours()
    {
        const QList<QRect> others{QRect(100, 100, 200, 150)};   // spans x 100..299, y 100..249
        // Near the right side: abut it (left edge = 300) and line the tops up.
        QCOMPARE(Fences::Geometry::snapToNeighbours(QRect(312, 108, 100, 80), others, 24), QRect(300, 100, 100, 80));
        // Near the left side: right edge abuts x=100; bottoms line up.
        QCOMPARE(Fences::Geometry::snapToNeighbours(QRect(-10, 165, 100, 80), others, 24), QRect(0, 170, 100, 80));
        // Below it: top abuts y=250, left edges line up.
        QCOMPARE(Fences::Geometry::snapToNeighbours(QRect(90, 262, 100, 80), others, 24), QRect(100, 250, 100, 80));
        // Above: bottom abuts y=100; right edges line up.
        QCOMPARE(Fences::Geometry::snapToNeighbours(QRect(205, 5, 100, 80), others, 24), QRect(200, 20, 100, 80));
        // Too far, or a threshold of 0: untouched.
        QCOMPARE(Fences::Geometry::snapToNeighbours(QRect(340, 108, 100, 80), others, 24), QRect(340, 108, 100, 80));
        QCOMPARE(Fences::Geometry::snapToNeighbours(QRect(312, 108, 100, 80), others, 0), QRect(312, 108, 100, 80));
        // Beside it but far below (no shared span): no side snap.
        QCOMPARE(Fences::Geometry::snapToNeighbours(QRect(312, 600, 100, 80), others, 24), QRect(312, 600, 100, 80));
        // The nearest of two candidates wins.
        const QList<QRect> two{QRect(0, 0, 100, 100), QRect(0, 200, 100, 100)};
        QCOMPARE(Fences::Geometry::snapToNeighbours(QRect(110, 195, 50, 50), two, 24), QRect(100, 200, 50, 50));
        // In a gap between two fences: the nearer side (5 px) beats the later, farther one (10 px).
        QCOMPARE(Fences::Geometry::snapToNeighbours(QRect(105, 0, 15, 100), {QRect(0, 0, 100, 100), QRect(130, 0, 100, 100)}, 24), QRect(100, 0, 15, 100));
    }
    void avoidOverlap()
    {
        const QSize area(1000, 800);
        const QList<QRect> others{QRect(100, 100, 200, 150)};
        QCOMPARE(Fences::Geometry::avoidOverlap(QRect(400, 400, 100, 80), others, area), QRect(400, 400, 100, 80)); // free
        // Mostly to its right: pushed out to the right, nothing else changes.
        QCOMPARE(Fences::Geometry::avoidOverlap(QRect(280, 120, 100, 80), others, area), QRect(300, 120, 100, 80));
        // Overlapping its bottom: pushed down.
        QCOMPARE(Fences::Geometry::avoidOverlap(QRect(150, 230, 100, 80), others, area), QRect(150, 250, 100, 80));
        // The nearest spot would leave the screen: take the next one.
        QCOMPARE(Fences::Geometry::avoidOverlap(QRect(5, 20, 100, 80), {QRect(0, 0, 200, 150)}, area), QRect(5, 150, 100, 80));
        // The nearest spots (left/right) hit the other fence: skip them, go above.
        const QList<QRect> row{QRect(100, 100, 200, 150), QRect(300, 100, 200, 150)};
        QCOMPARE(Fences::Geometry::avoidOverlap(QRect(240, 110, 100, 80), row, area), QRect(240, 20, 100, 80));
        // Nowhere free: left alone.
        QCOMPARE(Fences::Geometry::avoidOverlap(QRect(10, 10, 100, 80), {QRect(0, 0, 1000, 800)}, area), QRect(10, 10, 100, 80));
    }
    void snapSize()
    {
        const QList<QRect> others{QRect(400, 100, 200, 150)};
        // Right edge near its left side: abut. Bottom near its bottom: line up.
        QCOMPARE(Fences::Geometry::snapSize(QRect(100, 100, 290, 140), others, 24, QSize(160, 96)), QSize(300, 150));
        // Dragged into it: stop at its edge.
        QCOMPARE(Fences::Geometry::snapSize(QRect(100, 120, 380, 100), others, 24, QSize(160, 96)), QSize(300, 100));
        // Far away: untouched.
        QCOMPARE(Fences::Geometry::snapSize(QRect(100, 400, 250, 100), others, 24, QSize(160, 96)), QSize(250, 100));
        // Growing down into a fence below: stop above it.
        QCOMPARE(Fences::Geometry::snapSize(QRect(420, 0, 100, 140), others, 24, QSize(60, 60)), QSize(100, 100));
        // Below it, right edge near its right edge: line up.
        QCOMPARE(Fences::Geometry::snapSize(QRect(400, 260, 180, 100), others, 24, QSize(60, 60)), QSize(200, 100));
        // Above it, bottom near its top: abut.
        QCOMPARE(Fences::Geometry::snapSize(QRect(420, 0, 100, 90), others, 24, QSize(60, 60)), QSize(100, 100));
        // Overlapping its corner: cut the cheaper side (height 30 < width 60).
        QCOMPARE(Fences::Geometry::snapSize(QRect(100, 100, 360, 180), {QRect(400, 250, 200, 150)}, 24, QSize(60, 60)), QSize(360, 150));
        // Never below the minimum size.
        QCOMPARE(Fences::Geometry::snapSize(QRect(350, 120, 100, 100), others, 24, QSize(160, 96)), QSize(160, 100));
    }
};
QTEST_APPLESS_MAIN(GeometryTest)
#include "test_geometry.moc"
