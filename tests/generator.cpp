// SPDX-License-Identifier: MIT
#include "layout_checks.h"

using namespace Edgar;
using V = Vector2Int;
using P = PolygonGrid2D;
using L = OrthogonalLineGrid2D;
using T = TransformationGrid2D;
using Gen = GraphBasedGeneratorGrid2D<int>;
using Level = LevelDescriptionGrid2D<int>;
using Template = RoomTemplateGrid2D;
using Description = RoomDescriptionGrid2D;
using Mode = SimpleDoorModeGrid2D;
using Manual = ManualDoorModeGrid2D;
using Door = DoorGrid2D;
using Type = DoorType;
using Repeat = RoomTemplateRepeatMode;
using Config = GraphBasedGeneratorConfiguration<int>;

static Template Square(int size = 5) {
    return {P::GetSquare(size), Mode(1, 0), "square" + std::to_string(size)};
}
static Level Path(int count, const std::vector<Template>& templates, int corridor = -1) {
    Level level;
    for (int i = 0; i < count; ++i) {
        level.AddRoom(i, {corridor == i, templates});
        if (i)
            level.AddConnection(i - 1, i);
    }
    return level;
}
static LayoutGrid2D<int> Generate(const Level& level, int seed, Config config = {}) {
    Gen gen(level, config);
    gen.InjectRandomGenerator(seed);
    GeneratorRun run;
    auto layout = gen.GenerateLayout(run);
    CHECK(run.Success && run.Status == GenerationStatus::Success && layout);
    CHECK(gen.TimeTotal == run.Time && gen.IterationsCount == run.Iterations);
    VerifyLayout(level, layout);
    return layout;
}
TEST(LevelDescription_InvalidInput) {
    Level level;
    THROWS(Gen(level));
    THROWS(Description(false, {}));
    auto room = Description(false, {Square()});
    level.AddRoom(0, room);
    THROWS(level.AddRoom(0, room));
    THROWS(level.AddConnection(0, 1));
    THROWS(level.AddConnection(0, 0));
    THROWS(level.GetRoomDescription(1));
    level.AddRoom(1, room);
    THROWS(Gen(level));
    level.AddConnection(0, 1);
    THROWS(level.AddConnection(1, 0));
    THROWS(level.AddConnection(0, 1));
    level.AddRoom(2, {true, {Square()}});
    THROWS(level.GetGraph());
    level.AddConnection(2, 0);
    THROWS(level.GetGraphWithoutCorridors());
    level.AddRoom(3, {true, {Square()}});
    level.AddConnection(2, 3);
    level.AddConnection(3, 1);
    THROWS(level.GetGraph());
}
TEST(LevelDescription_CorridorGraphViews) {
    auto g = Path(5, {Square()}, 2);
    auto basic = g.GetGraphWithoutCorridors();
    CHECK(basic.VerticesCount == 4 && basic.HasEdge(1, 3));
    CHECK(!g.GetGraph().HasEdge(1, 3));
    CHECK(g.GetGraph(true, true).HasEdge(1, 3));
    CHECK(!g.GetGraph(true, true).HasEdge(3, 1));
    auto level = Path(1, {Square()});
    level.AddRoom(1, {true, {Square()}});
    level.AddRoom(2, {false, {Square()}});
    level.AddConnection(0, 1);
    level.AddConnection(2, 1);
    CHECK(level.GetGraphWithoutCorridors().HasEdge(0, 2));
    THROWS(level.GetGraph(true, true));
}
TEST(Chains_TreeCycleAndFixedBorder) {
    auto level = Path(10, {Square()});
    auto g = level.GetGraph();
    ChainDecompositionConfiguration config;
    config.MaxTreeSize = 3;
    BreadthFirstChainDecomposition<int> bfs(config);
    auto chains = bfs.GetChains(g);
    CHECK(chains.size() == 4);
    CHECK(chains.front().Nodes == std::vector<int>{0, 1, 2});
    std::vector<bool> walkable{true, true, false, false, false, false, true, true, true, true};
    using Utils = ChainDecompositionGraphUtils;
    auto border = Utils::MakeBorderNodesWalkable(g, walkable);
    CHECK(border == std::vector<bool>{true, true, true, false, false, true, true, true, true, true});
    CHECK(Utils::GetWalkableComponents(g, border) ==
          std::vector<std::vector<int>>{{0, 1, 2}, {5, 6, 7, 8, 9}});
    CHECK(Utils::GetReachableNodes(g, 4, border).empty());
    CHECK(Utils::GetReachableNodes(g, 0, border) == std::vector<int>{0, 1, 2});
    level.AddConnection(0, 2);
    level.AddConnection(4, 6);
    auto groups = bfs.GetChains(level.GetGraph());
    CHECK(groups.front().IsFromFace);
    std::vector<int> collected;
    for (const auto& chain : groups)
        collected.insert(collected.end(), chain.Nodes.begin(), chain.Nodes.end());
    std::sort(collected.begin(), collected.end());
    CHECK(collected == g.Vertices);
    auto path = Path(5, {Square()}, 2);
    TwoStageChainDecomposition<int> stage(path, bfs);
    auto two = stage.GetChains(path.GetGraph());
    CHECK(two.front().Nodes == std::vector<int>{0, 1, 3, 2});
}
TEST(Generator_SingleRoomAndSeededRandom) {
    Random rng(0);
    CHECK(rng.Next() == 1559595546 && rng.Next() == 1755192844);
    auto level = Path(1, {Square()});
    auto single = Generate(level, 0);
    CHECK(single.Rooms[0].Doors.empty());
    CHECK(single.Rooms[0].Position == V(0, 0));
}
TEST(Generator_DirectedDoors) {
    Template room(P::GetSquare(5),
                  Manual({Door({0, 2}, {0, 3}, {}, Type::Entrance), Door({5, 2}, {5, 3}, {}, Type::Exit),
                          Door({2, 0}, {3, 0}, {}, Type::Entrance)}));
    Template corridor(P::GetRectangle(3, 1), Manual({Door({0, 0}, {0, 1}, {}, Type::Entrance),
                                                     Door({3, 0}, {3, 1}, {}, Type::Exit)}));
    for (int reverse : {0, 1})
        for (int length : {0, 3}) {
            Level level;
            level.AddRoom(0, {false, {room}});
            level.AddRoom(1, {false, {room}});
            if (length == 0)
                level.AddConnection(reverse, 1 - reverse);
            else {
                level.AddRoom(2, {true, {corridor}});
                level.AddConnection(reverse, 2);
                level.AddConnection(2, 1 - reverse);
            }
            auto layout = Generate(level, 0);
            auto& from = layout.GetRoom(reverse);
            auto& to = layout.GetRoom(1 - reverse);
            CHECK(from.Doors.front().DoorLine == L({5, 3}, {5, 2}));
            CHECK(to.Doors.front().DoorLine == L({0, 2}, {0, 3}));
            CHECK(to.Position - from.Position == V(5 + length, 0));
        }
}
TEST(Generator_FixedPositionsAndShapes) {
    auto t = Square();
    for (int fixed : {0, 1}) {
        auto level = Path(4, {t});
        level.Constraints.push_back({fixed, V(20, 20), t});
        Generate(level, 0);
        level.AddConnection(3, 0);
        Generate(level, 0);
    }
    for (auto transforms : {std::vector<T>{T::Identity, T::Rotate90}, TransformationGrid2DHelper::GetAll()}) {
        Template rect(P::GetRectangle(5, 10), Mode(1, 0), "rect", {}, transforms);
        auto level = Path(4, {rect});
        level.Constraints.push_back({0, V(20, 20), rect, T::Rotate90});
        Generate(level, 0);
    }
    Template offset(P::GetSquare(5) + V(5, 10), Mode(1, 0));
    auto level = Path(4, {offset});
    level.Constraints.push_back({0, V(20, 20), offset});
    Generate(level, 0);
    level.Constraints.front().RoomTemplate = t;
    THROWS(Gen(level));
    level.Constraints.front().RoomTemplate = offset;
    level.Constraints.front().Transformation = T::Rotate90;
    THROWS(Gen(level));
}
TEST(Generator_FixedPathBothEnds) {
    auto t = Square(), t2 = Square(6), t3 = Square(7);
    for (int seed = 0; seed < 12; ++seed) {
        auto level = Path(4, {t});
        level.Constraints = {{0, V(0, 0), t}, {3, V(10, -5), t}};
        Generate(level, seed);
        level.AddRoom(4, {false, {t}});
        level.AddConnection(3, 4);
        level.Constraints.push_back({4, V(15, -5), t});
        Generate(level, seed);
        auto mixed = Path(4, {t, t2, t3});
        mixed.Constraints = {{0, V(0, 0), t}, {3, V(10, -5), t3}};
        Generate(mixed, seed);
    }
}
TEST(Generator_FixedCorridorAndNeighbors) {
    auto t = Square();
    auto level = Path(5, {t}, 2);
    level.Constraints = {{2, V(20, 20), t}};
    THROWS(Gen(level));
    level.Constraints = {{1, V(15, 20), t}, {2, V(20, 20), t}, {3, V(25, 20), t}};
    Generate(level, 0);
    level.Constraints.push_back({0, V(10, 20), t});
    level.Constraints.push_back({4, V(30, 20), t});
    Generate(level, 1);
    level.Constraints.back().Position = V(26, 20);
    CHECK(!Gen(level).GenerateLayout());
}
TEST(Generator_ReadmeCycle) {
    Template square(P::GetSquare(8), Mode(1, 1));
    Template rect(P::GetRectangle(6, 10), Mode(1, 1));
    Description description(false, {square, rect});
    Level level;
    for (int i = 0; i < 4; ++i)
        level.AddRoom(i, description);
    level.AddConnection(0, 1);
    level.AddConnection(0, 3);
    level.AddConnection(1, 2);
    level.AddConnection(2, 3);
    Gen generator(level);
    for (int seed = 0; seed < 100; ++seed) {
        generator.InjectRandomGenerator(Random(seed));
        auto layout = generator.GenerateLayout();
        VerifyLayout(level, layout);
    }
}

TEST(Generator_RepeatRules) {
    Template a(P::GetRectangle(6, 8), Mode(1, 0), "A", {}, TransformationGrid2DHelper::GetAll());
    Template b(P::GetSquare(5), Mode(1, 0), "B");
    auto path = Path(6, {a, b});
    Config config;
    config.ThrowIfRepeatModeNotSatisfied = true;
    config.MaxRestarts = 1;
    THROWS_AS(NoSuitableShapeForRoomException, Gen(path, config).GenerateLayout());
    config.RepeatModeOverride = Repeat::NoImmediate;
    for (int seed = 0; seed < 10; ++seed) {
        auto result = Generate(path, seed, config);
        for (int i = 1; i < 6; ++i)
            CHECK(result.GetRoom(i - 1).RoomTemplate != result.GetRoom(i).RoomTemplate);
    }
    auto corridor = Path(3, {a, b}, 1);
    auto result = Generate(corridor, 0, config);
    CHECK(result.GetRoom(0).RoomTemplate != result.GetRoom(2).RoomTemplate);
    path.RoomTemplateRepeatModeOverride = Repeat::NoRepeat;
    THROWS_AS(NoSuitableShapeForRoomException, Gen(path, config).GenerateLayout());
    path.RoomTemplateRepeatModeOverride = Repeat::AllowRepeat;
    Generate(path, 1, config);
    auto single = Path(3, {a});
    THROWS_AS(NoSuitableShapeForRoomException, Gen(single, config).GenerateLayout());
    config.RepeatModeOverride = Repeat::AllowRepeat;
    Generate(single, 1, config);
    auto fallback = Generate(Path(3, {a, b}), 1);
    CHECK(fallback.GetRoom(0).RoomTemplate == fallback.GetRoom(2).RoomTemplate);
    CHECK(fallback.GetRoom(1).RoomTemplate != fallback.GetRoom(2).RoomTemplate);
}
TEST(Generator_EarlyStoppingAndCancellation) {
    auto level = Path(5, {Square()});
    Config config;
    config.EarlyStopIfIterationsExceeded = 2;
    Gen limited(level, config);
    THROWS(limited.SetCancellationToken([] { return false; }));
    GeneratorRun run;
    CHECK(!limited.GenerateLayout(run));
    CHECK(run.Status == GenerationStatus::IterationLimit && !run.Success && run.Iterations == 2);
    config.EarlyStopIfTimeExceeded = std::chrono::milliseconds(0);
    CHECK(!Gen(level, config).GenerateLayout(run));
    CHECK(run.Status == GenerationStatus::TimeLimit && run.Iterations == 0);
    Gen g(level);
    bool cancel = true;
    g.SetCancellationToken([&] { return cancel; });
    CHECK(!g.GenerateLayout(run));
    CHECK(run.Status == GenerationStatus::Cancelled && run.Iterations == 0 && !run.Success);
    cancel = false;
    g.OnPerturbed = [&](const auto&) { cancel = true; };
    CHECK(!g.GenerateLayout(run));
    CHECK(run.Status == GenerationStatus::Cancelled && run.Iterations > 0);
    g.SetCancellationToken({});
    g.OnPerturbed = {};
    VerifyLayout(level, g.GenerateLayout(run));
    CHECK(run.Success && run.Status == GenerationStatus::Success);
    config.MaxRestarts = -1;
    THROWS(Gen(level, config));
    config = {};
    config.SimulatedAnnealingConfiguration = SimulatedAnnealingConfiguration(0, 10, 10, 0);
    THROWS(Gen(level, config));
}
TEST(Generator_EventsAndReplay) {
    auto level = Path(9, {Square(4), Square(6), Square(8)});
    level.AddConnection(3, 0);
    Config config;
    config.ChainDecompositionConfiguration.MaxTreeSize = 3;
    config.SimulatedAnnealingMaxBranching = 3;
    Gen g(level, config);
    int partial = 0, valid = 0, events = 0, perturbed = 0;
    g.OnPerturbed = [&](const auto& current) {
        CHECK(!current.Rooms.empty());
        for (const auto& r : current.Rooms)
            CHECK(r.Doors.empty());
        ++perturbed;
    };
    g.OnPartialValid = [&](const auto& current) {
        CHECK(current);
        ++partial;
    };
    g.OnValid = [&](const auto& layout) {
        VerifyLayout(level, layout);
        ++valid;
        THROWS_AS(std::logic_error, g.GenerateLayout());
    };
    g.OnSimulatedAnnealingEvent = [&](const auto& event) {
        CHECK(event.IterationsTotal >= event.IterationsSinceLastEvent);
        if (event.Type == SimulatedAnnealingEventType::LayoutGenerated)
            ++events;
    };
    const int seed = 23;
    g.InjectRandomGenerator(seed);
    auto first = g.GenerateLayout();
    CHECK(perturbed && events >= 2 && events == partial && valid == 1);
    auto other = Generate(level, seed, config);
    for (auto& room : first.Rooms) {
        const auto& expected = other.GetRoom(room.Room);
        CHECK(room.Position == expected.Position && room.Transformation == expected.Transformation);
        CHECK(room.RoomTemplate == expected.RoomTemplate && room.Doors.size() == expected.Doors.size());
        for (size_t i = 0; i < room.Doors.size(); ++i)
            CHECK(room.Doors[i].DoorLine == expected.Doors[i].DoorLine);
    }
    g.OnPerturbed = [](const auto&) { throw std::runtime_error("observer error"); };
    THROWS_AS(std::runtime_error, g.GenerateLayout());
    g.OnPerturbed = {};
    g.InjectRandomGenerator(seed);
    VerifyLayout(level, g.GenerateLayout());
    CHECK(valid == 2);
}
TEST(Generator_ClustersAndStringIds) {
    using S = std::string;
    using Recursive = RecursiveGraphBasedGeneratorGrid2D<S>;
    LevelDescriptionGrid2D<S> level;
    Description desc(false, {Square(3), Square(4)});
    for (auto v : {"start", "a", "b", "exit"})
        level.AddRoom(v, desc);
    level.AddConnection("start", "a");
    level.AddConnection("a", "b");
    level.AddConnection("b", "exit");
    THROWS(Recursive(level));
    level.Clusters = {{"start", "a"}, {"b", "exit"}};
    Recursive g(level);
    g.InjectRandomGenerator(15);
    auto result = g.GenerateLayout();
    VerifyLayout(level, result);
    CHECK(result.GetRoom("start").Doors[0].ToRoom == "a");
    THROWS(result.GetRoom("other"));
    level.Clusters[0].push_back("b");
    THROWS(Recursive(level));
    level.Clusters = {{"start"}, {"a", "b"}};
    THROWS(Recursive(level));
    GraphBasedGeneratorConfiguration<S> config;
    config.Chains = {{{"start", "a"}, 0}, {{"b", "exit"}, 1}};
    GraphBasedGeneratorGrid2D<S> manual(level, config);
    manual.InjectRandomGenerator(1);
    VerifyLayout(level, manual.GenerateLayout());
    config.Chains[1].Nodes = {"b"};
    THROWS(GraphBasedGeneratorGrid2D<S>(level, config));
}
TEST(Generator_SocketsDistanceAndPointDoors) {
    auto red = [] { return std::make_shared<NamedDoorSocket>("red"); };
    Template manual(P::GetSquare(5), Manual({Door({0, 2}, {0, 3}, red()), Door({5, 2}, {5, 3}, red()),
                                             Door({2, 0}, {3, 0}, red()), Door({2, 5}, {3, 5}, red())}));
    Generate(Path(2, {manual}), 0);
    auto level = Path(1, {manual});
    level.AddRoom(
        1, {false, {Template(P::GetSquare(5), Mode(1, 0, std::make_shared<NamedDoorSocket>("blue")))}});
    level.AddConnection(0, 1);
    GeneratorRun run;
    CHECK(!Gen(level).GenerateLayout(run));
    CHECK(run.Status == GenerationStatus::NoSolution && run.Iterations == 0);
    Template dot(P::GetRectangle(3, 4), Mode(0, 0), "point", {}, TransformationGrid2DHelper::GetAll());
    auto path = Path(5, {dot});
    path.MinimumRoomDistance = 1;
    for (int seed = 0; seed < 20; ++seed)
        Generate(path, seed);
    auto t = Square();
    auto fixed = Path(3, {t});
    fixed.Constraints = {{0, V(0, 0), t}, {1, V(5, 0), t}, {2, V(5, 5), t}};
    Generate(fixed, 0);
    Config noTouch;
    noTouch.RoomsCanTouch = false;
    CHECK(!Gen(fixed, noTouch).GenerateLayout());
    fixed.MinimumRoomDistance = 1;
    CHECK(!Gen(fixed).GenerateLayout());
    fixed.Constraints.back().Position = V(6, 5);
    Generate(fixed, 0);
}

TEST(Random_DotNetReferenceSeeds) {
    // First and 1024th values from System.Random(seed), including seeds that
    // wrap in .NET's unchecked initialization step.
    struct Row {
        int seed, first, last;
    };
    constexpr Row data[] = {{0, 1559595546, 1760053057},         {1, 534011718, 803961813},
                            {-7, 822959691, 1509865290},         {123, 2114319875, 124946983},
                            {INT32_MAX, 1559595546, 1741864127}, {INT32_MIN, 1559595546, 1741864127},
                            {161803398, 1639093931, 1737689401}, {1900000000, 1472305787, 932622604}};
    for (const auto& row : data) {
        Random rng(row.seed);
        CHECK(rng.Next() == row.first);
        for (int i = 1; i < 1023; ++i)
            rng.Next();
        CHECK(rng.Next() == row.last);
    }
}

TEST(Generator_CorridorKeepsDistinctPortsAtACorner) {
    const auto box = P::GetSquare(2);
    Template left(box, Manual({Door({2, 0}, {2, 0})}), "left");
    Template hall(box, Manual({Door({0, 0}, {0, 0}), Door({2, 0}, {2, 0})}), "hall");
    Template below(box, Manual({Door({0, 2}, {0, 2}), Door({2, 2}, {2, 2})}), "below");
    for (bool reverseOrder : {false, true}) {
        Level level;
        level.AddRoom(0, {false, {left}});
        level.AddRoom(1, {true, {hall}});
        level.AddRoom(2, {false, {below}});
        if (reverseOrder) {
            level.AddConnection(2, 1);
            level.AddConnection(1, 0);
        } else {
            level.AddConnection(0, 1);
            level.AddConnection(1, 2);
        }
        level.Constraints = {{0, V(-2, 0), left}, {1, V(0, 0), hall}, {2, V(0, -2), below}};
        for (int seed = 0; seed < 20; ++seed) {
            auto layout = Generate(level, seed);
            const auto& doors = layout.GetRoom(1).Doors;
            CHECK(doors.size() == 2 && doors[0].DoorLine.From != doors[1].DoorLine.From);
        }
    }
}
