// SPDX-License-Identifier: MIT
// Cases from Edgar.GeneralAlgorithmsTests, plus independent lattice checks.
#include "test.h"
#include <edgar/geometry.h>
#include <set>

using namespace Edgar;
using V = Vector2Int;
using L = OrthogonalLineGrid2D;
using D = L::Direction;
using T = TransformationGrid2D;
using P = PolygonGrid2D;
using O = PolygonOverlap;
using I = OrthogonalLineIntersection;
using G = GridPolygonPartitioning;

static const P plusShape(
    {{0, 2}, {0, 4}, {2, 4}, {2, 6}, {4, 6}, {4, 4}, {6, 4}, {6, 2}, {4, 2}, {4, 0}, {2, 0}, {2, 2}});
static const P elbow({{0, 0}, {0, 6}, {3, 6}, {3, 3}, {6, 3}, {6, 0}});
static const P concave({{0, 0}, {0, 8}, {8, 8}, {8, 2}, {6, 2}, {6, 6}, {2, 6}, {2, 0}});

TEST(Vector2Int_Transforms) {
    V v(2, 3);
    std::vector<V> transformed{{2, 3}, {3, -2}, {-2, -3}, {-3, 2}, {2, -3}, {-2, 3}, {3, 2}, {-3, -2}};
    for (auto t : TransformationGrid2DHelper::GetAll())
        CHECK(v.Transform(t) == transformed.at(int(t)));
    CHECK(V::ManhattanDistance(v, {-1, -1}) == 7);
    CHECK(V::EuclideanDistance(v, {-1, -1}) == 5);
    CHECK(V::MaxDistance(v, {-1, -1}) == 4);
    CHECK(v.DotProduct({4, -2}) == 2);
    CHECK(v.ElementWiseProduct({4, -2}) == V(8, -6));
    CHECK(v.RotateAroundCenter(-450) == V(-3, 2));
    CHECK(v.GetAdjacentVectors().size() == 4);
    CHECK(v.GetAdjacentAndDiagonalVectors().size() == 8);
    CHECK(v < V(2, 4) && v > V(2, 1) && v < V(3, 0));
    THROWS(v.RotateAroundCenter(45));
    THROWS(V(INT32_MAX, 0) + V(1, 0));
    THROWS(-V(0, INT32_MIN));
}
TEST(OrthogonalLine_DirectionsAndShrink) {
    L line({2, 1}, {2, 6});
    for (int deg : P::PossibleRotations) {
        L r = line.Rotate(deg);
        CHECK(r.Rotate(r.ComputeRotation()).GetDirection() == D::Right);
        CHECK(r.GetDirection() == L::RotateDirection(D::Top, deg));
        CHECK(r.SwitchOrientation().GetDirection() == L::GetOppositeDirection(r.GetDirection()));
        auto p = r.GetPoints();
        CHECK(p.size() == 6);
        for (int i = 0; i <= 5; ++i) {
            CHECK(p[i] == V(2, 1 + i).RotateAroundCenter(deg));
            CHECK(r.Contains(p[i]) == i && r.GetNthPoint(i) == p[i]);
        }
        CHECK(r.Contains(r.From - r.GetDirectionVector()) == -1);
        CHECK(r.Contains(r.To + r.GetDirectionVector()) == -1);
        CHECK(r.Contains(r.To + r.GetDirectionVector().RotateAroundCenter(90)) == -1);
        CHECK(r.Shrink(1, 2) == L(p[1], p[3]));
        CHECK(r.Shrink(2, 3).GetDirection() == r.GetDirection());
        CHECK(r.Shrink(2, 3).From == p[2]);
    }
    CHECK(L({}, {}).GetPoints() == std::vector<V>{{0, 0}});
    THROWS(L({1, 1}, {2, 2}));
    THROWS(L({0, 0}, {2, 0}, D::Top));
    THROWS(line.Shrink(3));
    THROWS(line.Rotate(45));
    THROWS(line.GetNthPoint(6));
    THROWS(L({}, {}).GetDirectionVector());
}
TEST(OrthogonalLineIntersection_Inclusive) {
    L a({0, 2}, {10, 2}), b({3, 4}, {3, 0}), c({8, 2}, {4, 2}), hit;
    CHECK(I::TryGetIntersection(a, b, hit) && hit == L({3, 2}, {3, 2}));
    CHECK(I::TryGetIntersection(a, c, hit) && hit == c.SwitchOrientation());
    CHECK(I::TryGetIntersection(b, L({3, 4}, {3, 7}), hit) && hit == L({3, 4}, {3, 4}));
    CHECK(!I::TryGetIntersection(b, c, hit));
    CHECK(I::GetIntersections({a, b}, {c}).size() == 1);
    CHECK(I::DoIntersect({a}, c));
    CHECK(!I::DoIntersect({b}, c));
    CHECK(I::PartitionByIntersection(a, {L({3, 2}, {3, 2}), c}) ==
          std::vector<L>{L({0, 2}, {2, 2}), L({9, 2}, {10, 2})});
    CHECK(I::PartitionByIntersection(a.SwitchOrientation(), {c}) ==
          std::vector<L>{L({10, 2}, {9, 2}), L({3, 2}, {0, 2})});
    CHECK(I::PartitionByIntersection(a, {L({0, 2}, {9, 2})}) == std::vector<L>{L({10, 2}, {10, 2})});
    THROWS(I::PartitionByIntersection(a, {b}));
    THROWS(I::PartitionByIntersection(a, {c, c}));
    THROWS(I::PartitionByIntersection(a, {L({4, 2}, {11, 2})}));
    auto lines = I::RemoveIntersections({a, b, c});
    std::set<V> unique;
    for (auto l : lines)
        for (V p : l.GetPoints())
            CHECK(unique.insert(p).second);
    CHECK(unique.size() == 15);
}
TEST(PolygonGrid2D_IntegrityAndTransforms) {
    auto p = PolygonGrid2DBuilder().AddPoint(0, 0).AddPoint(0, 2).AddPoint(4, 2).AddPoint(4, 0).Build();
    CHECK(p == P::GetRectangle(4, 2));
    CHECK(p.Scale({1, 2}) == P::GetSquare(4));
    CHECK((p + V(-3, 1)).BoundingRectangle == RectangleGrid2D({-3, 1}, {1, 3}));
    CHECK(p.GetLines().front() == L({4, 0}, {0, 0}));
    CHECK(p.Rotate(90) == P({{0, 0}, {2, 0}, {2, -4}, {0, -4}}));
    CHECK(p.Transform(T::MirrorX) == P({{0, 0}, {4, 0}, {4, -2}, {0, -2}}));
    CHECK(p.GetAllRotations().size() == 4 && p.GetAllTransformations().size() == 8);
    CHECK(GridPolygonUtils::NormalizePolygon(P({{4, 2}, {4, 0}, {0, 0}, {0, 2}})) == p);
    THROWS(P({{0, 0}, {0, 1}, {1, 1}}));
    THROWS(P({{0, 0}, {0, 1}, {1, 1}, {2, 0}}));
    THROWS(P({{0, 0}, {0, 1}, {0, 3}, {2, 3}, {2, 0}}));
    THROWS(P({{0, 0}, {2, 0}, {2, 2}, {0, 2}}));
    THROWS(P({{0, 0}, {0, 3}, {3, 3}, {3, 2}, {-1, 2}, {-1, 1}, {2, 1}, {2, 0}}));
    THROWS(p.Scale({-1, 1}));
    THROWS(P::GetRectangle(0, 3));
}
TEST(GridPolygonPartitioning_IndependentSets) {
    auto cover = G::BipartiteVertexCover(2, 3, {{0, 2}, {0, 3}, {1, 3}, {1, 4}});
    CHECK(cover.first.size() == 2 && cover.second.empty());
    auto other = G::BipartiteVertexCover(4, 2, {{0, 4}, {1, 4}, {1, 5}, {2, 5}, {3, 5}});
    CHECK(other.first.empty() && other.second.size() == 2);
    CHECK(G::BipartiteIndependentSet(2, 3, {{0, 2}, {0, 3}, {1, 3}, {1, 4}}).size() == 3);
    CHECK(G::BipartiteIndependentSet(4, 2, {{0, 4}, {1, 4}, {1, 5}, {2, 5}, {3, 5}}).size() == 4);
}

// Ray crossing at cell centers is independent of the rectangle partitioner.
static std::set<V> Cells(const P& polygon) {
    const auto& bounds = polygon.BoundingRectangle;
    const auto sides = polygon.GetLines();
    std::set<V> cells;
    for (int y = bounds.A.Y; y < bounds.B.Y; ++y)
        for (int x = bounds.A.X; x < bounds.B.X; ++x) {
            bool inside = false;
            for (const auto& s : sides)
                if ((s.From.Y > y) != (s.To.Y > y) && s.From.X > x)
                    inside = !inside;
            if (inside)
                cells.emplace(x, y);
        }
    return cells;
}
TEST(GridPolygonPartitioning_MinimumRectangles) {
    P iShape({{0, 0},
              {0, 3},
              {-1, 3},
              {-1, 5},
              {5, 5},
              {5, 3},
              {4, 3},
              {4, 0},
              {5, 0},
              {5, -2},
              {-1, -2},
              {-1, 0}});
    P stepped({{2, 0}, {2, 1}, {1, 1}, {1, 2}, {0, 2}, {0, 7}, {1, 7}, {1, 8}, {2, 8}, {2, 9},
               {7, 9}, {7, 8}, {8, 8}, {8, 7}, {9, 7}, {9, 2}, {8, 2}, {8, 1}, {7, 1}, {7, 0}});
    for (auto [shape, count] : std::vector<std::pair<P, size_t>>{
             {plusShape, 3}, {elbow, 2}, {iShape, 3}, {stepped, 5}, {concave, 3}}) {
        for (const auto& p : shape.GetAllTransformations()) {
            auto rectangles = G::GetPartitions(p);
            CHECK(rectangles.size() == count);
            auto expected = Cells(p);
            for (const auto& r : rectangles)
                for (int x = r.A.X; x < r.B.X; ++x)
                    for (int y = r.A.Y; y < r.B.Y; ++y)
                        CHECK(expected.erase({x, y}) == 1);
            CHECK(expected.empty());
        }
    }
    CHECK(G::GetPartitions(plusShape.Scale({1000000, 1000000})).size() == 3);
}
TEST(PolygonOverlap_RectanglesAndClearance) {
    auto s = P::GetSquare(6);
    CHECK(O::DoOverlap(s, {}, s, {}));
    CHECK(!O::DoOverlap(s, {}, s, {6, 0}));
    CHECK(O::DoTouch(s, {}, s, {6, 6}));
    CHECK(O::DoTouch(s, {}, s, {6, -3}, 3));
    CHECK(!O::DoTouch(s, {}, s, {6, -3}, 4));
    CHECK(O::DoHaveMinimumDistance(s, {}, s, {10, 10}, 4));
    CHECK(!O::DoHaveMinimumDistance(s, {}, s, {10, 10}, 5));
    CHECK(!O::DoHaveMinimumDistance(s, {}, s, {3, 3}, 0));
    CHECK(O::OverlapArea(s, {}, s, {-2, 1}) == 20);
    CHECK(O::OverlapArea(plusShape, {}, s, {}) == 20);
    CHECK(O::OverlapArea(P::GetSquare(100000), {}, P::GetSquare(100000), {}) == 10000000000LL);
    CHECK(O::GetDistance(elbow, {}, s, {6, 6}) == 3);
    THROWS(O::DoTouch(s, {}, s, {}, -1));
    THROWS(O::DoHaveMinimumDistance(s, {}, s, {}, -1));
}
TEST(PolygonOverlap_AlongLine) {
    using Events = std::vector<std::pair<V, bool>>;
    auto s = P::GetSquare(5), r = P::GetRectangle(2, 3);
    L up({0, 0}, {0, 10});
    CHECK(O::OverlapAlongLine(s, r + V(10, 10), {{0, 0}, {10, 0}}).empty());
    CHECK(O::OverlapAlongLine(s, r + V(0, 8), up) == Events{{{0, 4}, true}});
    CHECK(O::OverlapAlongLine(s, r, up) == Events{{{0, 0}, true}, {{0, 3}, false}});
    CHECK(O::OverlapAlongLine(s, r + V(0, -3), up).empty());
    s = P::GetSquare(6);
    CHECK(O::OverlapAlongLine(s, elbow, {{-2, 3}, {5, 3}}) == Events{{{-2, 3}, true}, {{3, 3}, false}});
    CHECK(O::OverlapAlongLine(s, elbow, {{3, 5}, {3, -2}}) == Events{{{3, 2}, true}});
    P inverted({{0, 0}, {0, 6}, {6, 6}, {6, 3}, {3, 3}, {3, 0}});
    CHECK(O::OverlapAlongLine(s, inverted, {{3, 2}, {3, -5}}) == Events{{{3, 2}, true}, {{3, -3}, false}});
    CHECK(O::OverlapAlongLine(elbow, elbow, {{-3, -5}, {-3, 2}}) == Events{{{-3, -2}, true}});
    P tall({{0, 0}, {0, 9}, {3, 9}, {3, 3}, {6, 3}, {6, 0}});
    CHECK(O::OverlapAlongLine(elbow, tall, {{3, 8}, {3, -2}}) == Events{{{3, 2}, true}});
    CHECK(O::OverlapAlongLine(elbow, elbow, {{3, 5}, {3, -2}}) == Events{{{3, 2}, true}});
    CHECK(O::OverlapAlongLine(plusShape, concave, {{0, -2}, {15, -2}}) ==
          Events{{{0, -2}, true}, {{2, -2}, false}, {{3, -2}, true}, {{6, -2}, false}});
}
TEST(PolygonOverlap_LatticeOracle) {
    const auto fixed = Cells(concave);
    for (const P& p : elbow.GetAllTransformations()) {
        auto moving = Cells(p);
        for (int y = -9; y <= 15; ++y) {
            L line({-9, y}, {15, y});
            if (y % 2)
                line = line.SwitchOrientation();
            auto events = O::OverlapAlongLine(p, concave, line);
            size_t index = 0;
            bool overlap = false;
            for (V x : line.GetPoints()) {
                if (index < events.size() && events[index].first == x)
                    overlap = events[index++].second;
                int area = 0;
                for (auto c : moving)
                    area += int(fixed.count(c + x));
                CHECK(overlap == (area > 0));
                CHECK(O::OverlapArea(p, x, concave, {}) == area);
            }
            CHECK(index == events.size());
        }
    }
}
