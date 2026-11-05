#include "04_Wire.h"
#include <algorithm>

bool Wire::endsAt(Point point) const
{
    return samePosition(start, point) || samePosition(end, point);
}

bool Wire::contains(Point point) const
{
    const double dx = end.x - start.x;
    const double dy = end.y - start.y;
    const double lengthSquared = dx * dx + dy * dy;
    if (lengthSquared == 0.0) return samePosition(start, point);

    const double along = ((point.x - start.x) * dx + (point.y - start.y) * dy) / lengthSquared;
    const double clamped = std::clamp(along, 0.0, 1.0);
    return samePosition({ start.x + clamped * dx, start.y + clamped * dy }, point);
}

bool Wire::connectsTo(const Wire& other) const
{
    return contains(other.start) || contains(other.end) || other.contains(start) || other.contains(end);
}
