// SPDX-License-Identifier: MIT
#pragma once
#include <edgar/geometry.h>

namespace Edgar::detail {
using Rectangles = std::vector<RectangleGrid2D>;
using Intervals = std::vector<std::pair<int, int>>;

// Positive for a gap, zero for contact and negative for intersecting interiors.
int64_t Separation(const Rectangles& a, Vector2Int pa, const Rectangles& b, Vector2Int pb);
int64_t Area(const Rectangles& a, Vector2Int pa, const Rectangles& b, Vector2Int pb);
Intervals Blocked(const Rectangles& moving, const Rectangles& fixed, const OrthogonalLineGrid2D& line,
                  Vector2Int fixedPosition = {}, int clearance = 0);
Intervals Merge(Intervals intervals);
std::vector<OrthogonalLineGrid2D> Subtract(const OrthogonalLineGrid2D& line, const Intervals& blocked);
} // namespace Edgar::detail
