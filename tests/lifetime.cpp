// SPDX-License-Identifier: MIT
#include "heap_check.h"
#include <edgar/edgar.h>

namespace {
using namespace Edgar;

// Exercise both the per-generator geometry cache and the per-search state.
// A dangling reference to an input template, output door or cloned description
// keeps the socket alive and is observable even outside a debug CRT build.
bool Exercise(int seed) {
    std::weak_ptr<const IDoorSocket> witness;
    {
        auto socket = std::make_shared<NamedDoorSocket>("lifetime");
        witness = socket;
        RoomTemplateGrid2D t(PolygonGrid2D::GetRectangle(5, 7), SimpleDoorModeGrid2D(1, 1, socket),
                             "rectangle", {}, TransformationGrid2DHelper::GetRotations());
        LevelDescriptionGrid2D<int> level;
        for (int i = 0; i < 4; ++i)
            level.AddRoom(i, {false, {t}});
        for (int i = 0; i < 4; ++i)
            level.AddConnection(i, (i + 1) % 4);
        GraphBasedGeneratorGrid2D<int> generator(level);
        generator.InjectRandomGenerator(seed);
        generator.OnValid = [](const auto& layout) {
            if (layout.Rooms.size() != 4)
                throw std::logic_error("Incomplete layout");
        };
        for (int i = 0; i < 3; ++i)
            if (!generator.GenerateLayout())
                return false;
        generator.BeginGeneration();
        if (generator.Step(1).Done)
            return false;
        generator.CancelGeneration();
        {
            GraphBasedGeneratorGrid2D<int> abandoned(level);
            abandoned.BeginGeneration();
            if (abandoned.Step(1).Done)
                return false;
        } // destroying a paused generator must release its continuation and callbacks
        generator.SetCancellationToken([] { return true; });
        if (generator.GenerateLayout() || generator.LastStatus != GenerationStatus::Cancelled)
            return false;
        GraphBasedGeneratorConfiguration<int> options;
        options.EarlyStopIfIterationsExceeded = 1;
        GraphBasedGeneratorGrid2D<int> limited(level, options);
        if (limited.GenerateLayout() || limited.LastStatus != GenerationStatus::IterationLimit)
            return false;
        level.Constraints = {{0, Vector2Int(), t}, {1, Vector2Int(), t}};
        if (GraphBasedGeneratorGrid2D<int>(level).GenerateLayout())
            return false;
        level.Constraints.push_back(level.Constraints.front());
        try {
            GraphBasedGeneratorGrid2D<int> invalid(level);
            return false;
        } catch (const std::invalid_argument&) {
        }
    }
    return witness.expired();
}
} // namespace

int main() {
    if (!Exercise(0))
        return 1;
    HeapCheck heap;
    for (int seed = 1; seed <= 100; ++seed) {
        if (!Exercise(seed)) {
            std::fprintf(stderr, "Ownership or generation check failed at seed %d\n", seed);
            return 1;
        }
    }
    if (!heap.Clean())
        return 1;
    std::printf("100 generator lifetimes passed, %s\n", HeapCheck::Mode);
}
