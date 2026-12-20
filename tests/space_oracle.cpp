// SPDX-License-Identifier: MIT
#include "test.h"
#include <edgar/configuration_spaces.h>
#include <set>

namespace {
using namespace Edgar;
using V = Vector2Int;
using P = PolygonGrid2D;
using Points = std::set<V>;
using D = ConfigurationSpaceDirection;

// A separate finite-grid oracle. Cast a ray from the centre of each unit
// cell, then tabulate the translations at which two occupied cells coincide.
// Neither the rectangle decomposition nor the line-sweep code is used here.
Points Cells(const P& p) {
    const auto& box = p.BoundingRectangle;
    const auto& vertices = p.GetPoints();
    Points occupied;
    for (int x = box.A.X; x < box.B.X; ++x)
        for (int y = box.A.Y; y < box.B.Y; ++y) {
            bool inside = false;
            V a = vertices.back();
            for (V b : vertices) {
                if (a.X == b.X && a.X > x && ((a.Y > y) != (b.Y > y)))
                    inside = !inside;
                a = b;
            }
            if (inside)
                occupied.insert({x, y});
        }
    return occupied;
}
Points Forbidden(const Points& moving, const Points& fixed) {
    Points positions;
    for (V m : moving)
        for (V f : fixed)
            positions.insert(f - m);
    return positions;
}
struct Port {
    V from, to, step;
};
std::vector<Port> Openings(const P& shape, int width, int margin) {
    std::vector<Port> result;
    const auto& vertices = shape.GetPoints();
    V a = vertices.back();
    for (V b : vertices) {
        int length = V::ManhattanDistance(a, b);
        V step{(b.X - a.X) / length, (b.Y - a.Y) / length};
        for (int i = margin; i + width <= length - margin; ++i)
            result.push_back({a + i * step, a + (i + width) * step, step});
        a = b;
    }
    return result;
}
Points Align(const std::vector<Port>& moving, const std::vector<Port>& fixed, const Points& blocked,
             int maxGap = 0) {
    Points result;
    for (auto a : moving)
        for (auto b : fixed) {
            if (a.step != -b.step)
                continue;
            for (int gap = 0; gap <= maxGap; ++gap) {
                V p = b.to - a.from + gap * V(a.step.Y, -a.step.X);
                if (!blocked.count(p))
                    result.insert(p);
            }
        }
    return result;
}
void Compare(const ConfigurationSpaceGrid2D& space, const Points& expected) {
    Points actual;
    size_t count = 0;
    for (const auto& line : space.Lines) {
        count += line.Length + 1;
        auto points = line.GetPoints();
        actual.insert(points.begin(), points.end());
    }
    CHECK(actual.size() == count);
    CHECK(actual == expected);
}
} // namespace

TEST(ConfigurationSpaces_ExhaustiveDoorAndCellOracle) {
    using namespace Edgar;
    std::vector<P> shapes = {P::GetRectangle(3, 5), P::GetSquare(5), P::GetRectangle(7, 4),
                             P({{0, 0}, {0, 5}, {2, 5}, {2, 2}, {6, 2}, {6, 0}}),
                             P({{-3, -2}, {-3, 6}, {0, 6}, {0, 1}, {4, 1}, {4, 6}, {6, 6}, {6, -2}})};
    for (auto t : TransformationGrid2DHelper::GetRotations(false))
        shapes.push_back(shapes[3].Transform(t));
    // Include both authored origins and the lower-left origin used internally.
    const auto originalCount = shapes.size();
    for (size_t i = 0; i < originalCount; ++i) {
        auto corner = shapes[i].BoundingRectangle.A;
        if (corner != V())
            shapes.push_back(shapes[i] + (-corner));
    }
    ConfigurationSpacesGenerator gen;
    const auto hall = P::GetSquare(3);
    const auto corridorCells = Cells(hall);
    for (const auto& moving : shapes)
        for (const auto& fixed : shapes) {
            const auto a = Cells(moving), b = Cells(fixed);
            const auto blocked = Forbidden(a, b);
            const auto blockedFirst = Forbidden(corridorCells, b),
                       blockedSecond = Forbidden(a, corridorCells);
            for (int length = 0; length <= 2; ++length)
                for (int left = 0; left <= 1; ++left)
                    for (int right = 0; right <= 1; ++right) {
                        SimpleDoorModeGrid2D ma(length, left), mb(length, right);
                        auto x = Openings(moving, length, left), y = Openings(fixed, length, right);
                        Compare(gen.GetConfigurationSpace(moving, ma, fixed, mb, D::FromFixedToMoving),
                                Align(x, y, blocked));
                        Compare(gen.GetConfigurationSpace(moving, ma, fixed, mb, D::FromMovingToFixed,
                                                          std::vector<int>{0, 1, 2}),
                                Align(x, y, blocked, 2));
                        // Each physical end is a different door, including when a point
                        // at a corner may be approached from either of two directions.
                        ManualDoorModeGrid2D manual(
                            {DoorGrid2D({0, 0}, {0, length}), DoorGrid2D({3, 0}, {3, length})});
                        std::vector<Port> ends[2] = {{{{0, 0}, {0, length}, {0, 1}}},
                                                     {{{3, length}, {3, 0}, {0, -1}}}};
                        if (!length) {
                            ends[0].push_back({{0, 0}, {0, 0}, {-1, 0}});
                            ends[1].push_back({{3, 0}, {3, 0}, {-1, 0}});
                        }
                        Points expected;
                        for (int i = 0; i <= 1; ++i) {
                            auto first = Align(ends[i], y, blockedFirst);
                            auto second = Align(x, ends[1 - i], blockedSecond);
                            for (V p : first)
                                for (V q : second)
                                    if (!blocked.count(p + q))
                                        expected.insert(p + q);
                        }
                        Compare(gen.GetConfigurationSpaceOverCorridor(moving, ma, fixed, mb, hall, manual,
                                                                      D::FromFixedToMoving),
                                expected);
                    }
        }
}

TEST(ConfigurationSpaces_AllDirectedSquareDoors) {
    using namespace Edgar;
    // For four independent walls there are 3^4 possible combinations of
    // undirected, entrance and exit doors on each room.
    const V shifts[] = {{5, 0}, {-5, 0}, {0, 5}, {0, -5}};
    const auto room = P::GetSquare(5);
    auto mode = [](int code) {
        return ManualDoorModeGrid2D({DoorGrid2D({0, 2}, {0, 3}, {}, DoorType(code % 3)),
                                     DoorGrid2D({5, 2}, {5, 3}, {}, DoorType(code / 3 % 3)),
                                     DoorGrid2D({2, 0}, {3, 0}, {}, DoorType(code / 9 % 3)),
                                     DoorGrid2D({2, 5}, {3, 5}, {}, DoorType(code / 27 % 3))});
    };
    ConfigurationSpacesGenerator gen;
    for (int i = 0; i < 81; ++i)
        for (int j = 0; j < 81; ++j) {
            auto moving = mode(i), fixed = mode(j);
            for (D dir : {D::FromFixedToMoving, D::FromMovingToFixed}) {
                Points expected;
                for (int wall = 0; wall < 4; ++wall) {
                    auto a = moving.Doors[wall].Type, b = fixed.Doors[wall ^ 1].Type;
                    if (dir == D::FromMovingToFixed)
                        std::swap(a, b);
                    if (a != DoorType::Exit && b != DoorType::Entrance)
                        expected.insert(shifts[wall]);
                }
                Compare(gen.GetConfigurationSpace(room, moving, room, fixed, dir), expected);
            }
        }
}
