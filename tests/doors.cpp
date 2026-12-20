// SPDX-License-Identifier: MIT
#include "test.h"
#include <edgar/configuration_spaces.h>
#include <set>

using namespace Edgar;
using V = Vector2Int;
using L = OrthogonalLineGrid2D;
using P = PolygonGrid2D;
using D = L::Direction;
using T = TransformationGrid2D;
using Mode = SimpleDoorModeGrid2D;
using Manual = ManualDoorModeGrid2D;
using Door = DoorGrid2D;
using Type = DoorType;
using DL = DoorLineGrid2D;
using Dir = ConfigurationSpaceDirection;
using Space = ConfigurationSpaceGrid2D;
using Gen = ConfigurationSpacesGenerator;
using Template = RoomTemplateGrid2D;

static std::set<V> Points(const std::vector<L>& lines) {
    std::set<V> result;
    for (const auto& line : lines)
        for (V p : line.GetPoints())
            result.insert(p);
    return result;
}
static void CheckSpace(const Space& space, const std::vector<L>& expected) {
    auto points = Points(space.Lines);
    auto wanted = Points(expected);
    if (points != wanted) {
        for (V v : points)
            if (!wanted.count(v))
                std::cerr << " extra " << v.ToStringShort();
        for (V v : wanted)
            if (!points.count(v))
                std::cerr << " missing " << v.ToStringShort();
        std::cerr << '\n';
    }
    CHECK(points == wanted);
    size_t count = 0;
    for (auto& line : space.Lines)
        count += line.Length + 1;
    CHECK(points.size() == count);
    if (!points.empty()) {
        Random rng(3);
        for (int i = 0; i < 20; ++i)
            CHECK(points.count(space.GetRandomPosition(rng)));
        for (auto v : space.ShuffleAndSamplePositions(5, rng))
            CHECK(points.count(v));
    }
}

TEST(Doors_SimpleAndManual) {
    const auto square = P::GetSquare(10);
    auto expected = Mode(2, 2).GetDoors(square);
    CHECK(expected.size() == 4);
    CHECK(Mode(10, 1).GetDoors(square).empty());
    CHECK(Mode(10, 0).GetDoors(square)[0].Line.GetDirection() == D::Left);
    THROWS(Mode(2, -1));
    Manual manual(DoorLinesGrid2D{
        {L({0, 2}, {0, 6}), 2}, {L({10, 2}, {10, 6}), 2}, {L({2, 0}, {6, 0}), 2}, {L({2, 10}, {6, 10}), 2}});
    auto actual = manual.GetDoors(square);
    CHECK(std::is_permutation(actual.begin(), actual.end(), expected.begin(), expected.end()));
    auto exact = Manual({Door({0, 6}, {0, 2})}).GetDoors(square);
    CHECK(exact == DoorLinesGrid2D{DL(L({0, 2}, {0, 2}, D::Top), 4)});
    auto corner = Manual({Door({0, 0}, {0, 0})}).GetDoors(square);
    CHECK(corner.size() == 2 && corner[0].Line.GetDirection() == D::Left &&
          corner[1].Line.GetDirection() == D::Top);
    CHECK(Manual({DL(L({}, {}), 0)}).GetDoors(square) == corner);
    CHECK(Manual({DL(L({}, {}, D::Top), 2)}).GetDoors(square) == DoorLinesGrid2D{DL(L({}, {}, D::Top), 2)});
    CHECK(Manual({DL(L({}, {}, D::Right), 0)}).GetDoors(square)[0].Line.GetDirection() == D::Left);
    THROWS_AS(UndirectedDoorLine, Manual({DL(L({}, {}), 2)}).GetDoors(square));
    THROWS_AS(DoorLineOutsideOfOutlineException, Manual({Door({1, 1}, {1, 2})}).GetDoors(square));
    THROWS_AS(DoorLineOutsideOfOutlineException, Manual({DL(L({0, 1}, {0, 9}), 2)}).GetDoors(square));
    for (int y : {0, 1, 2})
        THROWS_AS(DuplicateDoorPositionException,
                  Manual({DL(L({0, 0}, {0, 2}), 1), DL(L({0, y}, {0, 4}), 1)}).GetDoors(square));
    THROWS_AS(DuplicateDoorPositionException,
              Manual({Door({1, 0}, {2, 0}), Door({2, 0}, {1, 0})}).GetDoors(square));
}
TEST(Doors_MergingAndTransformations) {
    DL a(L({0, 1}, {0, 1}, D::Top), 1), b(L({0, 3}, {0, 4}), 1), c(L({0, 2}, {0, 2}, D::Top), 1);
    CHECK(DoorUtils::MergeDoorLines({a, b, c}) == DoorLinesGrid2D{DL(L({0, 1}, {0, 4}), 1)});
    c.Type = Type::Exit;
    CHECK(DoorUtils::MergeDoorLines({a, b, c}).size() == 3);
    c.Type = Type::Undirected;
    c.DoorSocket = std::make_shared<NamedDoorSocket>("special");
    CHECK(DoorUtils::MergeDoorLines({a, b, c}).size() == 3);
    auto all = TransformationGrid2DHelper::GetAll();
    auto square = P::GetSquare(10);
    Template t(square + V(-20, 3), Mode(1, 0), "square", {}, all);
    auto instances = Gen::GetRoomTemplateInstances(t);
    CHECK(instances.size() == 1 && instances[0].Transformations == all);
    CHECK(instances[0].RoomShape == square && instances[0].RoomTemplate == t);
    auto rect = Gen::GetRoomTemplateInstances({P::GetRectangle(5, 10), Mode(1, 0), "r", {}, all});
    CHECK(rect.size() == 2 && rect[0].RoomShape == P::GetRectangle(5, 10) &&
          rect[1].RoomShape == P::GetRectangle(10, 5));
    auto single = Gen::GetRoomTemplateInstances({square, Manual({Door({0, 0}, {1, 0})}), "door", {}, all});
    CHECK(single.size() == 8);
    std::vector<V> starts{{1, 0}, {0, 9}, {9, 10}, {10, 1}, {0, 10}, {10, 0}, {0, 0}, {10, 10}};
    for (const auto& item : single) {
        CHECK(item.DoorLines.size() == 1 && item.Transformations.size() == 1);
        auto d = item.DoorLines[0];
        CHECK(d.Length == 1 && d.Line.From == starts[int(item.Transformations[0])]);
        CHECK(d.Line.From == d.Line.To);
    }
}
TEST(Doors_DirectedAndSocketCompatibility) {
    Gen gen;
    auto s = P::GetSquare(5);
    Manual doors({Door({5, 2}, {5, 3}, {}, Type::Exit), Door({0, 2}, {0, 3}, {}, Type::Entrance),
                  Door({2, 5}, {3, 5}), Door({2, 0}, {3, 0}, {}, Type::Entrance)});
    CheckSpace(gen.GetConfigurationSpace(s, doors, s, doors, Dir::FromFixedToMoving),
               {{{5, 0}, {5, 0}}, {{0, 5}, {0, 5}}});
    CheckSpace(gen.GetConfigurationSpace(s, doors, s, doors, Dir::FromMovingToFixed),
               {{{-5, 0}, {-5, 0}}, {{0, -5}, {0, -5}}});
    auto corridor = P::GetRectangle(3, 1);
    Manual forward({Door({0, 0}, {0, 1}, {}, Type::Entrance), Door({3, 0}, {3, 1}, {}, Type::Exit)});
    Manual backward({Door({0, 0}, {0, 1}, {}, Type::Exit), Door({3, 0}, {3, 1}, {}, Type::Entrance)});
    CheckSpace(
        gen.GetConfigurationSpaceOverCorridor(s, doors, s, doors, corridor, forward, Dir::FromFixedToMoving),
        {{{8, 0}, {8, 0}}});
    CheckSpace(
        gen.GetConfigurationSpaceOverCorridor(s, doors, s, doors, corridor, backward, Dir::FromFixedToMoving),
        {});
    Manual ends({Door({2, 5}, {3, 5}), Door({2, 0}, {3, 0})});
    Manual vertical({Door({0, 0}, {1, 0}), Door({0, 3}, {1, 3})});
    CheckSpace(gen.GetConfigurationSpaceOverCorridor(s, ends, s, ends, P::GetRectangle(1, 3), vertical,
                                                     Dir::FromFixedToMoving),
               {{{0, -8}, {0, -8}}, {{0, 8}, {0, 8}}});
    Mode red(1, 1, std::make_shared<NamedDoorSocket>("red")),
        red2(1, 1, std::make_shared<NamedDoorSocket>("red"));
    Mode blue(1, 1, std::make_shared<NamedDoorSocket>("blue"));
    CHECK(!gen.GetConfigurationSpace(s, red, s, red2).Lines.empty());
    CHECK(gen.GetConfigurationSpace(s, red, s, blue).Lines.empty());
    CHECK(gen.GetConfigurationSpace(s, red, s, Mode(1, 1)).Lines.empty());
    struct Always : IDoorSocket {
        bool IsCompatibleWith(const IDoorSocket*) const override { return true; }
    };
    Mode any(1, 1, std::make_shared<Always>());
    THROWS(gen.GetConfigurationSpace(s, red, s, any));
    CHECK(!gen.GetConfigurationSpace(s, any, s, Mode(1, 1)).Lines.empty());
}
TEST(ConfigurationSpaces_SquaresAndIntersections) {
    Gen gen;
    Mode d(1, 0);
    auto a = P::GetSquare(3), b = P::GetSquare(5);
    CheckSpace(gen.GetConfigurationSpace(a, d, b, d),
               {{{-2, 5}, {4, 5}}, {{-2, -3}, {4, -3}}, {{5, -2}, {5, 4}}, {{-3, -2}, {-3, 4}}});
    Mode m(1, 1);
    CheckSpace(gen.GetConfigurationSpace(a, m, b, m),
               {{{0, 5}, {2, 5}}, {{0, -3}, {2, -3}}, {{5, 0}, {5, 2}}, {{-3, 0}, {-3, 2}}});
    THROWS(gen.GetConfigurationSpace(a, d, b, d, std::vector<int>{}));
    auto shift = [&](int dx) {
        auto space = gen.GetConfigurationSpace(a, d, a, d);
        for (auto& line : space.Lines)
            line = line + V(dx, 0);
        return space;
    };
    int count = 0;
    auto best = ConfigurationSpacesGrid2D::GetMaximumIntersection({shift(-3), shift(3), shift(10)}, count);
    CHECK(count == 2);
    CheckSpace(best, {{{0, -2}, {0, 2}}});
    CHECK(ConfigurationSpacesGrid2D::GetMaximumIntersection({}, count).Lines.empty() && count == 0);
}
TEST(ConfigurationSpaces_CorridorShapes) {
    Gen gen;
    auto room = P::GetSquare(5);
    Mode d(1, 0);
    Manual vertical({Door({1, 0}, {0, 0}), Door({0, 2}, {1, 2})});
    Manual horizontal({Door({0, 1}, {0, 0}), Door({2, 0}, {2, 1})});
    CheckSpace(gen.GetConfigurationSpaceOverCorridor(room, d, room, d, P::GetRectangle(1, 2), vertical),
               {{{-4, 7}, {4, 7}}, {{-4, -7}, {4, -7}}});
    CheckSpace(gen.GetConfigurationSpaceOverCorridor(room, d, room, d, P::GetRectangle(2, 1), horizontal),
               {{{7, -4}, {7, 4}}, {{-7, -4}, {-7, 4}}});
    P elbow({{0, 1}, {0, 2}, {2, 2}, {2, 0}, {1, 0}, {1, 1}});
    Manual corner({Door({0, 1}, {0, 2}), Door({2, 0}, {1, 0})});
    CheckSpace(gen.GetConfigurationSpaceOverCorridor(room, d, room, d, elbow, corner), {{{-6, 2}, {-6, 6}},
                                                                                        {{-5, 2}, {-5, 6}},
                                                                                        {{-6, 6}, {-2, 6}},
                                                                                        {{-6, 5}, {-2, 5}},
                                                                                        {{2, -6}, {6, -6}},
                                                                                        {{2, -5}, {6, -5}},
                                                                                        {{5, -2}, {5, -6}},
                                                                                        {{6, -2}, {6, -6}}});
    // Regression: upstream marks this case Ignore because the far endpoint could overlap the corridor.
    Manual inNotch({Door({1, 1}, {0, 1})});
    Manual left({Door({0, 0}, {1, 0}), Door({0, 2}, {1, 2})});
    CheckSpace(gen.GetConfigurationSpaceOverCorridor(elbow, inNotch, room, d, P::GetSquare(2), left), {});
}
TEST(ConfigurationSpaces_CorridorRotationsAndPoints) {
    Gen gen;
    auto all = TransformationGrid2DHelper::GetAll();
    for (int length : {0, 1, 2}) {
        auto endpoint = gen.GetRoomTemplateInstances({P::GetSquare(5), Mode(length ? 1 : 0, 0)})[0];
        Manual ends({Door({1, 0}, {1, 0}), Door({1, 2}, {1, 2})});
        if (length)
            ends.Doors = {Door({0, 0}, {1, 0}), Door({1, 0}, {2, 0}), Door({0, 2}, {1, 2}),
                          Door({1, 2}, {2, 2})};
        if (length == 2) {
            ends.Doors.emplace_back(V(0, 0), V(0, 2));
            ends.Doors.emplace_back(V(2, 0), V(2, 2));
        }
        auto corridors = gen.GetRoomTemplateInstances({P::GetSquare(2), ends, "c", {}, all});
        CheckSpace(gen.GetConfigurationSpaceOverCorridors(endpoint, endpoint, corridors),
                   {{{-5, 7}, {5, 7}}, {{-5, -7}, {5, -7}}, {{7, -5}, {7, 5}}, {{-7, -5}, {-7, 5}}});
    }
    auto endpoint = gen.GetRoomTemplateInstances({P::GetRectangle(5, 4), Mode(0, 2)})[0];
    Manual pins({Door({1, 0}, {1, 0}), Door({1, 2}, {1, 2})});
    auto rotated = gen.GetRoomTemplateInstances({P::GetSquare(2), pins, "pins", {}, {T::Rotate90}});
    CheckSpace(gen.GetConfigurationSpaceOverCorridors(endpoint, endpoint, rotated),
               {{{-7, 0}, {-7, 0}}, {{7, 0}, {7, 0}}});
}
