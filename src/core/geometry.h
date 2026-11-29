#pragma once
#include <QMargins>
#include <QRect>
#include <QString>
#include <QList>

namespace Fences::Geometry {

// Edge whose distance to rect is <= threshold (ties: left, right, top, bottom), else "none".
QString nearestEdge(const QRect &rect, const QSize &area, int threshold);
// Free rect clamped inside area (shrinking if larger than the area).
QRect clamped(const QRect &rect, const QSize &area);
// Expanded rect of a fence docked on edge: flush to that edge (inset by clearance), clamped.
QRect docked(const QRect &free, const QString &edge, const QSize &area, const QMargins &clearance);
// Part of the fence body visible at progress (0 hidden .. 1 shown), in fence-local coordinates.
QRect visibleBody(const QString &edge, const QSize &size, double progress, int thickness);
// Fence-to-fence snapping (others = the other fences' rects, same screen).
// Move r so an edge within threshold abuts or lines up with a neighbour's edge.
QRect snapToNeighbours(const QRect &r, const QList<QRect> &others, int threshold);
// r if it overlaps nothing; else the nearest spot beside a fence that is free and
// inside area; else r unchanged.
QRect avoidOverlap(const QRect &r, const QList<QRect> &others, const QSize &area);
// Size for a fence resized to r (top-left fixed): right/bottom edges snap to
// neighbours and stop at them, never below minimum.
QSize snapSize(const QRect &r, const QList<QRect> &others, int threshold, const QSize &minimum);
// Handle rect in fence-local coordinates: on the docked edge, centered, length 0 = full side.
QRect handle(const QString &edge, const QSize &size, int thickness, int length);

}
