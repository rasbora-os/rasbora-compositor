// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_WM_OVERVIEW_OVERVIEW_GEOMETRY_H_
#define CUTEFISH_WM_OVERVIEW_OVERVIEW_GEOMETRY_H_

#include <cmath>

#include "base/geometry.h"

namespace cutefish::wm {

inline double distance(const base::PointF &a, const base::PointF &b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

// The edges count, but an empty rectangle at the origin holds nothing.
inline bool containsWithEdges(const base::RectF &rect, const base::PointF &point)
{
    if (rect.width() == 0 && rect.height() == 0)
        return false;
    return point.x() >= rect.left() && point.x() <= rect.right() && point.y() >= rect.top()
            && point.y() <= rect.bottom();
}

} // namespace cutefish::wm

#endif // CUTEFISH_WM_OVERVIEW_OVERVIEW_GEOMETRY_H_
