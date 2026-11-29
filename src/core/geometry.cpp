#include <climits>
#include "geometry.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cmath>

namespace Fences::Geometry {
QString nearestEdge(const QRect &rect, const QSize &area, int threshold)
{
    if (rect.isEmpty() || area.isEmpty() || threshold < 0)
        return QStringLiteral("none");
    // Use geometric outer boundaries, not QRect's inclusive right()/bottom().
    const std::array<qint64, 4> distances = {
        std::abs(qint64(rect.x())),
        std::abs(qint64(area.width()) - rect.x() - rect.width()),
        std::abs(qint64(rect.y())),
        std::abs(qint64(area.height()) - rect.y() - rect.height())
    };
    const std::array<QString, 4> edges = {
        QStringLiteral("left"), QStringLiteral("right"),
        QStringLiteral("top"), QStringLiteral("bottom")
    };
    const auto best = std::min_element(distances.begin(), distances.end());
    return *best <= threshold ? edges[std::distance(distances.begin(), best)] : QStringLiteral("none");
}
QRect clamped(const QRect &rect, const QSize &area)
{
    if (rect.isEmpty() || area.isEmpty())
        return {};
    const int width = std::min(rect.width(), area.width());
    const int height = std::min(rect.height(), area.height());
    return QRect(std::clamp(rect.x(), 0, area.width() - width),
                 std::clamp(rect.y(), 0, area.height() - height), width, height);
}
QRect docked(const QRect &free, const QString &edge, const QSize &area, const QMargins &clearance)
{
    QRect result = clamped(free, area);
    if (result.isEmpty())
        return {};
    // Only the selected edge's clearance applies. Saturate to the available
    // travel rather than shrinking the body to honor an impossible clearance.
    const int horizontalTravel = area.width() - result.width();
    const int verticalTravel = area.height() - result.height();
    if (edge == QLatin1String("left"))
        result.moveLeft(std::clamp(clearance.left(), 0, horizontalTravel));
    else if (edge == QLatin1String("right"))
        result.moveLeft(horizontalTravel - std::clamp(clearance.right(), 0, horizontalTravel));
    else if (edge == QLatin1String("top"))
        result.moveTop(std::clamp(clearance.top(), 0, verticalTravel));
    else if (edge == QLatin1String("bottom"))
        result.moveTop(verticalTravel - std::clamp(clearance.bottom(), 0, verticalTravel));
    return result;
}
QRect visibleBody(const QString &edge, const QSize &size, double progress, int thickness)
{
    if (size.isEmpty())
        return {};
    const bool vertical = edge == QLatin1String("left") || edge == QLatin1String("right");
    const bool horizontal = edge == QLatin1String("top") || edge == QLatin1String("bottom");
    if (!vertical && !horizontal)
        return QRect(QPoint(), size);
    const int extent = vertical ? size.width() : size.height();
    thickness = std::clamp(thickness, 1, extent);
    // NaN is treated as collapsed; infinities saturate at their endpoints.
    progress = std::isnan(progress) ? 0.0 : std::clamp(progress, 0.0, 1.0);
    const int visible = qRound(thickness + (extent - thickness) * progress);
    // Animation always exposes a full-side strip, even at progress zero.
    // The shortened collapsed handle is a separate hit/paint rectangle.
    if (edge == QLatin1String("left"))
        return QRect(0, 0, visible, size.height());
    if (edge == QLatin1String("right"))
        return QRect(size.width() - visible, 0, visible, size.height());
    if (edge == QLatin1String("top"))
        return QRect(0, 0, size.width(), visible);
    return QRect(0, size.height() - visible, size.width(), visible);
}
QRect handle(const QString &edge, const QSize &size, int thickness, int length)
{
    if (size.isEmpty())
        return {};
    const bool vertical = edge == QLatin1String("left") || edge == QLatin1String("right");
    const bool horizontal = edge == QLatin1String("top") || edge == QLatin1String("bottom");
    if (!vertical && !horizontal)
        return {};
    const int extent = vertical ? size.width() : size.height();
    const int side = vertical ? size.height() : size.width();
    thickness = std::clamp(thickness, 1, extent);
    length = length <= 0 ? side : std::min(length, side);
    const int offset = (side - length) / 2;
    if (edge == QLatin1String("left"))
        return QRect(0, offset, thickness, length);
    if (edge == QLatin1String("right"))
        return QRect(size.width() - thickness, offset, thickness, length);
    if (edge == QLatin1String("top"))
        return QRect(offset, 0, length, thickness);
    return QRect(offset, size.height() - thickness, length, thickness);
}

namespace {
// Exclusive right/bottom edges keep the arithmetic flush (abutting rects touch, don't overlap).
int right(const QRect &r) { return r.x() + r.width(); }
int bottom(const QRect &r) { return r.y() + r.height(); }
// Spans [a0,a1) and [b0,b1) overlap after widening b by slack on both sides.
bool spans(int a0, int a1, int b0, int b1, int slack) { return a0 < b1 + slack && a1 > b0 - slack; }
// Nearest candidate delta within threshold, else 0.
int nearest(const QList<int> &deltas, int threshold) {
    int best = 0; bool found = false;
    for (int d : deltas)
        if (std::abs(d) <= threshold && (!found || std::abs(d) < std::abs(best))) { best = d; found = true; }
    return best;
}
}
QRect snapToNeighbours(const QRect &r, const QList<QRect> &others, int threshold) {
    QList<int> dx, dy;
    for (const auto &o : others) {
        if (spans(r.y(), bottom(r), o.y(), bottom(o), threshold))
            dx << right(o) - r.x() << o.x() - right(r) << o.x() - r.x() << right(o) - right(r);
        if (spans(r.x(), right(r), o.x(), right(o), threshold))
            dy << bottom(o) - r.y() << o.y() - bottom(r) << o.y() - r.y() << bottom(o) - bottom(r);
    }
    return r.translated(nearest(dx, threshold), nearest(dy, threshold));
}
QRect avoidOverlap(const QRect &r, const QList<QRect> &others, const QSize &area) {
    auto free = [&](const QRect &c) {
        if (c.x() < 0 || c.y() < 0 || right(c) > area.width() || bottom(c) > area.height())
            return false;
        for (const auto &o : others)
            if (c.intersects(o))
                return false;
        return true;
    };
    if (!std::any_of(others.begin(), others.end(), [&](const QRect &o) { return r.intersects(o); }))
        return r;
    QRect best = r; int bestDistance = INT_MAX;
    for (const auto &o : others)
        for (const QPoint p : {QPoint(o.x() - r.width(), r.y()), QPoint(right(o), r.y()),
                               QPoint(r.x(), o.y() - r.height()), QPoint(r.x(), bottom(o))}) {
            const QRect c(p, r.size());
            const int distance = std::abs(p.x() - r.x()) + std::abs(p.y() - r.y());
            if (distance < bestDistance && free(c)) { best = c; bestDistance = distance; }
        }
    return best;
}
QSize snapSize(const QRect &r, const QList<QRect> &others, int threshold, const QSize &minimum) {
    QList<int> dw, dh;
    for (const auto &o : others) {
        const bool sideBySide = spans(r.y(), bottom(r), o.y(), bottom(o), 0);
        const bool stacked = spans(r.x(), right(r), o.x(), right(o), 0);
        if (sideBySide && o.x() > r.x()) dw << o.x() - right(r);
        if (!sideBySide && spans(r.y(), bottom(r), o.y(), bottom(o), threshold)) dw << right(o) - right(r);
        if (stacked && o.y() > r.y()) dh << o.y() - bottom(r);
        if (!stacked && spans(r.x(), right(r), o.x(), right(o), threshold)) dh << bottom(o) - bottom(r);
    }
    QRect s(r.topLeft(), r.size() + QSize(nearest(dw, threshold), nearest(dh, threshold)));
    for (const auto &o : others) {
        if (!s.intersects(o)) continue;
        // Stop at the neighbour, cutting whichever side costs less.
        const int cutW = o.x() > s.x() ? right(s) - o.x() : INT_MAX, cutH = o.y() > s.y() ? bottom(s) - o.y() : INT_MAX;
        if (cutW <= cutH && cutW != INT_MAX) s.setWidth(o.x() - s.x());
        else if (cutH != INT_MAX) s.setHeight(o.y() - s.y());
    }
    return s.size().expandedTo(minimum);
}
}
