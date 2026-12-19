// SPDX-License-Identifier: MIT
// Fixtures from Edgar.Examples/Grid2D/ComplexDungeonExample.cs on upstream dev.
#include "layout_checks.h"
#include <thread>

using namespace Edgar;
namespace {
LevelDescriptionGrid2D<int> ComplexDungeon() {
    using P = PolygonGrid2D;
    using T = RoomTemplateGrid2D;
    using Simple = SimpleDoorModeGrid2D;
    using Manual = ManualDoorModeGrid2D;
    using Door = DoorGrid2D;
    auto rotations = TransformationGrid2DHelper::GetRotations();
    Simple mode(1, 2);
    std::vector<T> normal{
        {P::GetRectangle(15, 19), mode, "Normal 1", {}, rotations},
        {P::GetRectangle(13, 15), mode, "Normal 2", {}, rotations},
        {P({{-11, 6}, {-5, 6}, {-5, 5}, {-3, 5}, {-3, 6}, {2, 6},   {2, 5},  {4, 5},  {4, 6},   {10, 6},
            {10, -1}, {4, -1}, {4, 0},  {2, 0},  {2, -1}, {-3, -1}, {-3, 0}, {-5, 0}, {-5, -1}, {-11, -1}}),
         mode,
         "Normal 3",
         {},
         rotations},
        {P({{-39, 1},
            {-37, 1},
            {-37, 10},
            {-39, 10},
            {-39, 15},
            {-26, 15},
            {-26, 10},
            {-28, 10},
            {-28, 1},
            {-26, 1},
            {-26, -4},
            {-39, -4}}),
         mode,
         "Normal 4",
         {},
         rotations},
        {P({{-14, 3},
            {0, 3},
            {0, 5},
            {-14, 5},
            {-14, 12},
            {8, 12},
            {8, -4},
            {-6, -4},
            {-6, -6},
            {8, -6},
            {8, -13},
            {-14, -13}}),
         mode, "Normal 5"},
        {P::GetSquare(13), mode, "Normal 6"},
        {P::GetRectangle(12, 17), Simple(1, 3), "Normal 7", {}, rotations}};
    P corners({{-8, 7},
               {-7, 7},
               {-7, 8},
               {3, 8},
               {3, 7},
               {4, 7},
               {4, -3},
               {3, -3},
               {3, -4},
               {-7, -4},
               {-7, -3},
               {-8, -3}});
    T reward(corners, mode, "Reward");
    LevelDescriptionGrid2D<int> level;
    level.MinimumRoomDistance = 2;
    for (int i = 0; i < 15; ++i) {
        std::vector<T> templates;
        switch (i) {
            case 0:
                templates.emplace_back(P::GetSquare(11), mode, "Spawn");
                break;
            case 5:
                templates.push_back({P::GetSquare(26), Simple(1, 4), "Boss", {}, rotations});
                break;
            case 6:
                templates.emplace_back(P({{-3, 4}, {4, 4}, {4, -1}, {-3, -1}}),
                                       Manual({Door({4, 2}, {4, 1}), Door({-3, 2}, {-3, 1}),
                                               Door({0, 4}, {1, 4}), Door({0, -1}, {1, -1})}),
                                       "Exit");
                break;
            case 8:
                templates.emplace_back(corners, mode, "Shop");
                break;
            case 10:
            case 12:
                templates.push_back(reward);
                break;
            case 11:
                templates.push_back({P::GetRectangle(20, 26), Simple(1, 4), "Hub 1", {}, rotations});
                break;
            default:
                templates = normal;
                break;
        }
        level.AddRoom(i, {false, templates});
    }
    std::vector<T> halls;
    for (int w : {4, 6, 8})
        halls.push_back({P::GetRectangle(w, 3),
                         Manual({Door({0, 1}, {0, 2}), Door({w, 1}, {w, 2})}),
                         "Corridor",
                         {},
                         rotations});
    int next = 15;
    const std::pair<int, int> edges[] = {{0, 1},   {1, 2},   {2, 3},   {3, 4},  {4, 5},  {5, 6},
                                         {2, 7},   {7, 8},   {8, 9},   {9, 10}, {10, 7}, {3, 11},
                                         {11, 12}, {12, 13}, {13, 14}, {14, 11}};
    for (auto [a, b] : edges) {
        level.AddRoom(next, {true, halls});
        level.AddConnection(a, next);
        level.AddConnection(b, next);
        ++next;
    }
    return level;
}
} // namespace

TEST(Generator_ComplexDungeon) {
    auto level = ComplexDungeon();
    GraphBasedGeneratorGrid2D<int> generator(level);
    for (int seed : {0, 1, 42, 100}) {
        generator.InjectRandomGenerator(seed);
        auto layout = generator.GenerateLayout();
        CHECK(layout.Rooms.size() == 31);
        VerifyLayout(level, layout);
    }
}

TEST(Stepping_ComplexDungeonMatchesOneShot) {
    auto level = ComplexDungeon();
    GraphBasedGeneratorGrid2D<int> sync(level), frames(level);
    int completed = 0;
    frames.OnValid = [&](const auto&) { ++completed; };
    bool sawAnnealing = false;
    for (int seed = 0; seed < 24; ++seed) {
        GeneratorRun reference;
        sync.InjectRandomGenerator(seed);
        auto expected = sync.GenerateLayout(reference);
        CHECK(expected && reference.Success);
        frames.InjectRandomGenerator(seed);
        frames.BeginGeneration();
        CHECK(frames.IsGenerating() && frames.LastStatus == GenerationStatus::Running);
        int iterations = 0, slices = 0;
        const int budget = seed % 3 == 0 ? 1 : (seed % 3 == 1 ? 3 : 13);
        while (frames.IsGenerating()) {
            auto step = frames.Step(budget);
            CHECK(step.Run.Iterations >= iterations && step.Run.Iterations - iterations <= budget);
            CHECK(step.Run.Iterations == frames.IterationsCount);
            iterations = step.Run.Iterations;
            CHECK(++slices <= 10000);
            CHECK(step.Done != frames.IsGenerating());
            if (!step.Done) {
                CHECK(!step.Layout && !step.Run.Success && step.Run.Status == GenerationStatus::Running);
                CHECK(completed == seed);
                continue;
            }
            CHECK(step.Run.Success && step.Run.Status == GenerationStatus::Success);
            CHECK(step.Run.Iterations == reference.Iterations && step.Run.Restarts == reference.Restarts);
            CHECK(completed == seed + 1 && slices > 1);
            sawAnnealing |= iterations > 31;
            VerifyLayout(level, step.Layout);
            for (const auto& actual : step.Layout.Rooms) {
                const auto& target = expected.GetRoom(actual.Room);
                CHECK(actual.Position == target.Position && actual.Outline == target.Outline);
                CHECK(actual.RoomTemplate == target.RoomTemplate &&
                      actual.Transformation == target.Transformation);
                CHECK(actual.Doors.size() == target.Doors.size());
                for (size_t i = 0; i < actual.Doors.size(); ++i) {
                    const auto& a = actual.Doors[i];
                    const auto& b = target.Doors[i];
                    CHECK(a.ToRoom == b.ToRoom && a.DoorLine == b.DoorLine &&
                          a.DoorLine.GetDirection() == b.DoorLine.GetDirection());
                }
            }
        }
    }
    CHECK(sawAnnealing && completed == 24);
}

TEST(Stepping_CancellationBudgetsAndReuse) {
    auto level = ComplexDungeon();
    using Generator = GraphBasedGeneratorGrid2D<int>;
    Generator g(level);
    THROWS(g.Step(1));
    g.InjectRandomGenerator(7);
    g.BeginGeneration();
    THROWS(g.BeginGeneration());
    THROWS(g.GenerateLayout());
    THROWS(g.Step(0));
    THROWS(g.Step(1, std::chrono::milliseconds(-1)));
    THROWS(g.InjectRandomGenerator(5));
    auto first = g.Step(1);
    CHECK(!first.Done && first.Run.Iterations == 1 && g.IsGenerating());
    g.CancelGeneration();
    CHECK(!g.IsGenerating() && g.LastStatus == GenerationStatus::Cancelled);
    THROWS(g.Step(1));
    g.CancelGeneration();
    g.InjectRandomGenerator(7);
    VerifyLayout(level, g.GenerateLayout());
    g.OnPerturbed = [&](const auto&) { g.CancelGeneration(); };
    g.BeginGeneration();
    while (g.IsGenerating()) {
        auto s = g.Step(2);
        if (s.Done)
            CHECK(s.Run.Status == GenerationStatus::Cancelled && !s.Layout);
    }
    CHECK(g.LastStatus == GenerationStatus::Cancelled);
    GraphBasedGeneratorConfiguration<int> options;
    options.EarlyStopIfIterationsExceeded = 5;
    Generator limited(level, options);
    limited.BeginGeneration();
    CHECK(!limited.Step(2).Done);
    CHECK(!limited.Step(2).Done);
    auto end = limited.Step(2);
    CHECK(end.Done && !end.Layout && end.Run.Status == GenerationStatus::IterationLimit);
    CHECK(end.Run.Iterations == 5 && !limited.IsGenerating());
    options.EarlyStopIfTimeExceeded = std::chrono::milliseconds(0);
    Generator timed(level, options);
    timed.BeginGeneration();
    auto timeout = timed.Step(5);
    CHECK(timeout.Done && timeout.Run.Status == GenerationStatus::TimeLimit && !timeout.Layout);
}

TEST(Stepping_SoftTimeSliceDoesNotEndTheSearch) {
    using namespace std::chrono;
    auto level = ComplexDungeon();
    GraphBasedGeneratorGrid2D<int> g(level);
    g.InjectRandomGenerator(7);
    int observed = 0;
    g.OnPerturbed = [&](const auto&) {
        if (++observed == 1)
            std::this_thread::sleep_for(milliseconds(4));
    };
    g.BeginGeneration();
    GenerationStep<int> step;
    // The first observer invocation alone exceeds the one-millisecond slice.
    // Slow machines may also yield during the initial configuration space pass.
    do {
        step = g.Step(100000, milliseconds(1));
        if (step.Done)
            break;
    } while (!observed);
    CHECK(!step.Done && g.IsGenerating() && step.Run.Status == GenerationStatus::Running);
    CHECK(observed == 1 && !step.Layout && step.Run.Time >= 1);
    auto completed = g.Step(100000);
    CHECK(completed.Done && completed.Run.Success && !g.IsGenerating());
    VerifyLayout(level, completed.Layout);
}
