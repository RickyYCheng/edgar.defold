// SPDX-License-Identifier: MIT
#include <edgar/geometry.h>
#include "matching.h"

namespace Edgar {
using G = GridPolygonPartitioning;
using V = Vector2Int;
using Line = OrthogonalLineGrid2D;
using Ring = std::vector<V>;

std::pair<std::vector<int>, std::vector<int>> G::BipartiteVertexCover(int left, int right,
                                                                      const Pairs& edges) {
    detail::Matching matching(left, right, edges);
    std::pair<std::vector<int>, std::vector<int>> cover;
    for (int i = 0; i < left + right; ++i)
        if (matching.InCover(i))
            (i < left ? cover.first : cover.second).push_back(i);
    return cover;
}
std::vector<int> G::BipartiteIndependentSet(int left, int right, const Pairs& edges) {
    detail::Matching matching(left, right, edges);
    std::vector<int> independent;
    for (int i = 0; i < left + right; ++i)
        if (!matching.InCover(i))
            independent.push_back(i);
    return independent;
}

namespace {
bool Reflex(const Ring& ring, size_t i) {
    const size_t n = ring.size();
    V a = ring[i] - ring[(i + n - 1) % n], b = ring[(i + 1) % n] - ring[i];
    return int64_t(a.X) * b.Y > int64_t(a.Y) * b.X;
}

// Continue the incident side through a reflex corner until the first boundary hit.
// Work on the vertices, never on a grid proportional to the bounding box.
V Shoot(const Ring& p, size_t i, bool horizontal) {
    const size_t n = p.size();
    V origin = p[i], neighbor = p[(i + 1) % n];
    if ((neighbor.Y == origin.Y) != horizontal)
        neighbor = p[(i + n - 1) % n];
    V d = Line(neighbor, origin).GetDirectionVector();
    V end;
    int64_t best = INT64_MAX;
    for (size_t j = 0; j < n; ++j) {
        V a = p[j], b = p[(j + 1) % n];
        if ((a.Y == b.Y) == horizontal)
            continue;
        V hit = horizontal ? V(a.X, origin.Y) : V(origin.X, a.Y);
        if (Line(a, b).Contains(hit) < 0)
            continue;
        int dist = (hit - origin).DotProduct(d);
        if (dist > 0 && dist < best) {
            end = hit;
            best = dist;
        }
    }
    if (best == INT64_MAX)
        throw std::logic_error("Missing polygon boundary");
    return end;
}

std::vector<Line> SelectDiagonals(const Ring& p) {
    // Two perpendicular diagonals conflict even when they share only an endpoint.
    std::vector<Line> horizontal, vertical;
    for (size_t i = 0; i < p.size(); ++i) {
        if (!Reflex(p, i))
            continue;
        for (bool h : {true, false}) {
            V hit = Shoot(p, i, h);
            if (hit < p[i])
                continue;
            auto it = std::find(p.begin(), p.end(), hit);
            if (it != p.end() && Reflex(p, size_t(it - p.begin())))
                (h ? horizontal : vertical).emplace_back(p[i], hit);
        }
    }
    int left = int(horizontal.size()), right = int(vertical.size());
    std::vector<std::pair<int, int>> conflicts;
    for (int i = 0; i < left; ++i)
        for (int j = 0; j < right; ++j) {
            Line result;
            if (OrthogonalLineIntersection::TryGetIntersection(horizontal[i], vertical[j], result))
                conflicts.emplace_back(i, left + j);
        }
    std::vector<Line> selected;
    for (int i : G::BipartiteIndependentSet(left, right, conflicts))
        selected.push_back(i < left ? horizontal[i] : vertical[i - left]);
    return selected;
}

Ring Slice(const Ring& p, size_t first, size_t last) {
    Ring result;
    for (size_t i = first;; i = (i + 1) % p.size()) {
        V a = i == first ? p[last] : p[(i + p.size() - 1) % p.size()];
        V b = p[i];
        V c = i == last ? p[first] : p[(i + 1) % p.size()];
        if ((a.X == b.X) != (b.X == c.X))
            result.push_back(b);
        if (i == last)
            break;
    }
    if (result.size() < 4)
        throw std::logic_error("Unexpected degenerate partition");
    return result;
}
} // namespace

std::vector<RectangleGrid2D> G::GetPartitions(const PolygonGrid2D& polygon) {
    if (polygon.GetPoints().size() == 4)
        return {polygon.BoundingRectangle};
    std::vector<RectangleGrid2D> result;
    const auto diagonals = SelectDiagonals(polygon.GetPoints());
    std::vector<Ring> stack{polygon.GetPoints()};
    while (!stack.empty()) {
        auto p = std::move(stack.back());
        stack.pop_back();
        if (p.size() == 4) {
            result.emplace_back(p[0], p[2]);
            continue;
        }
        // Split on a maximal set of non-crossing good diagonals, then resolve
        // each remaining reflex corner with a single horizontal cut.
        size_t a = 0, b = 0;
        for (const auto& cut : diagonals) {
            auto start = std::find(p.begin(), p.end(), cut.From);
            auto end = std::find(p.begin(), p.end(), cut.To);
            if (start != p.end() && end != p.end() && Reflex(p, size_t(start - p.begin())) &&
                Reflex(p, size_t(end - p.begin()))) {
                a = size_t(start - p.begin());
                b = size_t(end - p.begin());
                break;
            }
        }
        if (a == b) {
            while (a < p.size() && !Reflex(p, a))
                ++a;
            if (a == p.size())
                throw std::logic_error("Missing reflex vertex");
            V end = Shoot(p, a, true);
            for (b = 0; b < p.size(); ++b) {
                if (Line(p[b], p[(b + 1) % p.size()]).Contains(end) >= 0)
                    break;
            }
            if (b == p.size())
                throw std::logic_error("Missing cut endpoint");
            if (p[b] != end) {
                ++b;
                if (p[b % p.size()] == end)
                    b %= p.size();
                else {
                    p.insert(p.begin() + b, end);
                    if (b <= a)
                        ++a;
                }
            }
        }
        stack.push_back(Slice(p, a, b));
        stack.push_back(Slice(p, b, a));
    }
    return result;
}
} // namespace Edgar
