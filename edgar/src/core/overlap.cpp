// SPDX-License-Identifier: MIT
#include "overlap.h"

namespace Edgar {
using Rect = RectangleGrid2D;
using V = Vector2Int;
using Line = OrthogonalLineGrid2D;
using Polygon = PolygonGrid2D;

namespace {
int64_t Gap(int a1, int a2, int pa, int b1, int b2, int pb) {
    int64_t delta = int64_t(pa) - pb;
    return std::max(delta + a1 - b2, int64_t(b1) - a2 - delta);
}
int64_t IntersectLength(int a1, int a2, int pa, int b1, int b2, int pb) {
    int64_t delta = int64_t(pa) - pb;
    return std::min(delta + a2, int64_t(b2)) - std::max(delta + a1, int64_t(b1));
}
int64_t Gap(const Rect& a, V pa, const Rect& b, V pb) {
    return std::max(Gap(a.A.X, a.B.X, pa.X, b.A.X, b.B.X, pb.X), Gap(a.A.Y, a.B.Y, pa.Y, b.A.Y, b.B.Y, pb.Y));
}
auto Parts(const Polygon& p) {
    return GridPolygonPartitioning::GetPartitions(p);
}
} // namespace

namespace detail {
int64_t Separation(const Rectangles& a, V pa, const Rectangles& b, V pb) {
    int64_t gap = INT64_MAX;
    for (const auto& r : a)
        for (const auto& s : b)
            gap = std::min(gap, Gap(r, pa, s, pb));
    return gap;
}
int64_t Area(const Rectangles& a, V pa, const Rectangles& b, V pb) {
    int64_t area = 0;
    for (const auto& r : a)
        for (const auto& s : b) {
            auto dx = IntersectLength(r.A.X, r.B.X, pa.X, s.A.X, s.B.X, pb.X);
            if (dx <= 0)
                continue;
            auto dy = IntersectLength(r.A.Y, r.B.Y, pa.Y, s.A.Y, s.B.Y, pb.Y);
            if (dy > 0)
                area += dx * dy;
        }
    return area;
}
Intervals Merge(Intervals ranges) {
    std::sort(ranges.begin(), ranges.end());
    size_t count = 0;
    for (auto [lo, hi] : ranges) {
        if (count && lo <= int64_t(ranges[count - 1].second) + 1)
            ranges[count - 1].second = std::max(hi, ranges[count - 1].second);
        else
            ranges[count++] = {lo, hi};
    }
    ranges.resize(count);
    return ranges;
}

// A translation q is forbidden iff A+q intersects B, expanded by clearance.
// Project each open Minkowski difference onto the directed, inclusive grid line.
Intervals Blocked(const Rectangles& moving, const Rectangles& fixed, const Line& line, V fixedPosition,
                  int clearance) {
    Intervals ranges;
    V d = line.Length ? line.GetDirectionVector() : V{};
    for (const auto& a : moving)
        for (const auto& b : fixed) {
            int64_t lo = 0, hi = line.Length;
            auto axis = [&](int a0, int a1, int b0, int b1, int origin, int pos, int step) {
                int64_t start = int64_t(pos) + b0 - a1 - clearance + 1 - origin;
                int64_t end = int64_t(pos) + b1 - a0 + clearance - 1 - origin;
                if (!step)
                    return start <= 0 && end >= 0;
                lo = std::max(lo, step > 0 ? start : -end);
                hi = std::min(hi, step > 0 ? end : -start);
                return lo <= hi;
            };
            if (axis(a.A.X, a.B.X, b.A.X, b.B.X, line.From.X, fixedPosition.X, d.X) &&
                axis(a.A.Y, a.B.Y, b.A.Y, b.B.Y, line.From.Y, fixedPosition.Y, d.Y))
                ranges.emplace_back(int(lo), int(hi));
        }
    return Merge(std::move(ranges));
}
std::vector<Line> Subtract(const Line& line, const Intervals& blocked) {
    std::vector<Line> result;
    int64_t next = 0;
    for (auto [start, end] : blocked) {
        if (next < start)
            result.emplace_back(line.GetNthPoint(int(next)), line.GetNthPoint(start - 1),
                                line.GetDirection());
        next = int64_t(end) + 1;
    }
    if (next <= line.Length)
        result.emplace_back(line.GetNthPoint(int(next)), line.To, line.GetDirection());
    return result;
}
} // namespace detail

bool PolygonOverlap::DoOverlap(const Rect& a, const Rect& b) {
    return Gap(a, {}, b, {}) < 0;
}
bool PolygonOverlap::DoOverlap(const Rect& a, V pa, const Rect& b, V pb) {
    return Gap(a, pa, b, pb) < 0;
}
bool PolygonOverlap::DoOverlap(const Polygon& a, V pa, const Polygon& b, V pb) {
    return !DoHaveMinimumDistance(a, pa, b, pb, 0);
}
int64_t PolygonOverlap::OverlapArea(const Polygon& a, V pa, const Polygon& b, V pb) {
    if (!DoOverlap(a.BoundingRectangle, pa, b.BoundingRectangle, pb))
        return 0;
    return detail::Area(Parts(a), pa, Parts(b), pb);
}
bool PolygonOverlap::DoTouch(const Polygon& a, V pa, const Polygon& b, V pb, int minimumLength) {
    if (minimumLength < 0)
        throw std::invalid_argument("Negative length");
    if (Gap(a.BoundingRectangle, pa, b.BoundingRectangle, pb) > 0)
        return false;
    auto left = Parts(a), right = Parts(b);
    for (const auto& r : left)
        for (const auto& s : right) {
            auto dx = IntersectLength(r.A.X, r.B.X, pa.X, s.A.X, s.B.X, pb.X);
            auto dy = IntersectLength(r.A.Y, r.B.Y, pa.Y, s.A.Y, s.B.Y, pb.Y);
            if ((dx == 0 && dy >= minimumLength) || (dy == 0 && dx >= minimumLength))
                return true;
        }
    return false;
}
bool PolygonOverlap::DoHaveMinimumDistance(const Polygon& a, V pa, const Polygon& b, V pb,
                                           int minimumDistance) {
    if (minimumDistance < 0)
        throw std::invalid_argument("Negative minimum distance");
    return Gap(a.BoundingRectangle, pa, b.BoundingRectangle, pb) >= minimumDistance ||
           detail::Separation(Parts(a), pa, Parts(b), pb) >= minimumDistance;
}
int PolygonOverlap::GetDistance(const Polygon& a, V pa, const Polygon& b, V pb) {
    return detail::Coordinate(std::max<int64_t>(0, detail::Separation(Parts(a), pa, Parts(b), pb)));
}
std::vector<std::pair<V, bool>> PolygonOverlap::OverlapAlongLine(const Polygon& moving, const Polygon& fixed,
                                                                 const Line& line) {
    std::vector<std::pair<V, bool>> result;
    for (auto [a, b] : detail::Blocked(Parts(moving), Parts(fixed), line)) {
        result.emplace_back(line.GetNthPoint(a), true);
        if (b < line.Length)
            result.emplace_back(line.GetNthPoint(b + 1), false);
    }
    return result;
}
} // namespace Edgar
