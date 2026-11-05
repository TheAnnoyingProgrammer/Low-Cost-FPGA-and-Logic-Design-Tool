#pragma once

#include "05_Support.h"

struct Wire
{
    Point start;
    Point end;

    bool endsAt(Point point) const;
    bool contains(Point point) const;
    bool connectsTo(const Wire& other) const;
};
