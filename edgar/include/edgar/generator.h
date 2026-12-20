// SPDX-License-Identifier: MIT
#pragma once

#include <edgar/chains.h>
#include <edgar/configuration_spaces.h>
#include <chrono>
#include <functional>

namespace Edgar {

struct SimulatedAnnealingConfiguration {
    int Cycles = 50;
    int TrialsPerCycle = 100;
    int MaxIterationsWithoutSuccess = 100;
    int MaxStageTwoFailures = 10000;
    bool HandleTreesGreedily = true;
    SimulatedAnnealingConfiguration() = default;
    SimulatedAnnealingConfiguration(int cycles, int trials, int noSuccess, int failures)
        : Cycles(cycles), TrialsPerCycle(trials), MaxIterationsWithoutSuccess(noSuccess),
          MaxStageTwoFailures(failures) {}
    static SimulatedAnnealingConfiguration GetDefaultConfiguration() { return {}; }
    SimulatedAnnealingConfiguration SmartClone() const { return *this; }
};

class SimulatedAnnealingConfigurationProvider {
    std::vector<SimulatedAnnealingConfiguration> settings_;
    bool uniform_;

public:
    SimulatedAnnealingConfigurationProvider() : settings_(1), uniform_(true) {}
    SimulatedAnnealingConfigurationProvider(const SimulatedAnnealingConfiguration& config)
        : settings_{config}, uniform_(true) {}
    explicit SimulatedAnnealingConfigurationProvider(std::vector<SimulatedAnnealingConfiguration> settings)
        : settings_(std::move(settings)), uniform_(false) {}
    const SimulatedAnnealingConfiguration& GetConfiguration(int chainNumber) const {
        if (chainNumber < 0)
            throw std::invalid_argument("Negative chain number");
        return settings_.at(uniform_ ? 0 : chainNumber);
    }
    const std::vector<SimulatedAnnealingConfiguration>& GetAllConfigurations() const { return settings_; }
    SimulatedAnnealingConfigurationProvider SmartClone() const { return *this; }
};

enum class SimulatedAnnealingEventType { LayoutGenerated, RandomRestart, OutOfIterations, StageTwoFailure };
struct SimulatedAnnealingEventArgs {
    SimulatedAnnealingEventType Type;
    int IterationsSinceLastEvent;
    int IterationsTotal;
    int LayoutsGenerated;
    int ChainNumber;
    bool ResetsIterationsSinceLastEvent;
};

struct GeneratorOptions {
    bool RoomsCanTouch = true;
    std::optional<int> EarlyStopIfIterationsExceeded;
    std::optional<std::chrono::milliseconds> EarlyStopIfTimeExceeded;
    std::optional<RoomTemplateRepeatMode> RepeatModeOverride;
    bool ThrowIfRepeatModeNotSatisfied = false;
    Edgar::ChainDecompositionConfiguration ChainDecompositionConfiguration;
    SimulatedAnnealingConfigurationProvider SimulatedAnnealingConfiguration;
    int SimulatedAnnealingMaxBranching = 5;
    bool OptimizeCorridorConstraints = false;
    int MaxRestarts = 32;
    std::shared_ptr<const IDoorSocketResolver> DoorSocketResolver;
};

template <class TRoom> struct GraphBasedGeneratorConfiguration : GeneratorOptions {
    std::vector<Chain<TRoom>> Chains;
    GraphBasedGeneratorConfiguration SmartClone() const { return *this; }
};

enum class GenerationStatus { Success, NoSolution, IterationLimit, TimeLimit, Cancelled, Running };
struct GeneratorRun {
    bool Success = false;
    int64_t Time = 0; // milliseconds
    int Iterations = 0;
    GenerationStatus Status = GenerationStatus::NoSolution;
    int Restarts = 0;
};
template <class TRoom> struct GenerationStep {
    bool Done = false;
    LayoutGrid2D<TRoom> Layout;
    GeneratorRun Run;
};

struct GeneratorException : std::runtime_error {
    using std::runtime_error::runtime_error;
};
struct NoSuitableShapeForRoomException : GeneratorException {
    using GeneratorException::GeneratorException;
};

namespace detail {
struct IndexedRoom {
    int Room;
    int TemplateIndex;
    Vector2Int Position;
    TransformationGrid2D Transformation;
    std::vector<LayoutDoorGrid2D<int>> Doors;
};
using IndexedLayout = std::vector<IndexedRoom>;
struct GeneratorCallbacks {
    std::function<void(const IndexedLayout&)> Perturbed, PartialValid;
    std::function<void(const SimulatedAnnealingEventArgs&)> Annealing;
    std::function<bool()> Cancelled;
};

class GeneratorEngine {
    struct Impl;
    std::unique_ptr<Impl> impl_;

public:
    GeneratorEngine(LevelDescriptionGrid2D<int> level, GraphBasedGeneratorConfiguration<int> config,
                    bool recursive);
    ~GeneratorEngine();
    void Begin(Random& random, GeneratorCallbacks callbacks);
    bool Advance(int iterations, std::chrono::milliseconds timeBudget, GeneratorRun& run,
                 IndexedLayout& layout);
    void Reset();
    bool IsGenerating() const;
};
} // namespace detail

template <class TRoom> class GraphBasedGeneratorGrid2D {
    using Description = LevelDescriptionGrid2D<TRoom>;
    using Config = GraphBasedGeneratorConfiguration<TRoom>;
    using Layout = LayoutGrid2D<TRoom>;
    using LayoutCallback = std::function<void(const Layout&)>;
    Description level_;
    std::vector<TRoom> ids_;
    std::unique_ptr<detail::GeneratorEngine> engine_;
    std::function<bool()> cancelled_;
    bool earlyStopping_ = false;
    bool stepping_ = false;
    bool cancelRequested_ = false;
    Random random_;

    Layout Convert(const detail::IndexedLayout& source) const {
        Layout result;
        result.Rooms.reserve(source.size());
        for (const auto& item : source) {
            const auto& id = ids_.at(item.Room);
            const auto& description = level_.GetRoomDescription(id);
            const auto& t = description.RoomTemplates.at(item.TemplateIndex);
            result.Rooms.push_back({id,
                                    t.Outline.Transform(item.Transformation),
                                    item.Position,
                                    description.IsCorridor,
                                    t,
                                    description,
                                    item.Transformation,
                                    {}});
            auto& doors = result.Rooms.back().Doors;
            for (const auto& door : item.Doors)
                doors.push_back({id, ids_.at(door.ToRoom), door.DoorLine, door.Socket, door.Type});
        }
        return result;
    }

protected:
    GraphBasedGeneratorGrid2D(const Description& level, const Config& config, bool recursive)
        : level_(level),
          earlyStopping_(config.EarlyStopIfIterationsExceeded || config.EarlyStopIfTimeExceeded),
          random_(int(std::chrono::steady_clock::now().time_since_epoch().count() & 0x7fffffff)) {
        auto graph = level_.GetGraph();
        ids_ = graph.Vertices;
        LevelDescriptionGrid2D<int> indexed;
        indexed.Name = level_.Name;
        indexed.MinimumRoomDistance = level_.MinimumRoomDistance;
        indexed.RoomTemplateRepeatModeDefault = level_.RoomTemplateRepeatModeDefault;
        indexed.RoomTemplateRepeatModeOverride = level_.RoomTemplateRepeatModeOverride;
        for (int i = 0; i < graph.VerticesCount; ++i)
            indexed.AddRoom(i, level_.GetRoomDescription(ids_[i]));
        for (const auto& e : graph.Edges)
            indexed.AddConnection(graph.Index(e.From), graph.Index(e.To));
        for (const auto& constraint : level_.Constraints)
            indexed.Constraints.push_back({graph.Index(constraint.Room), constraint.Position,
                                           constraint.RoomTemplate, constraint.Transformation});
        for (const auto& cluster : level_.Clusters) {
            indexed.Clusters.emplace_back();
            for (const auto& r : cluster)
                indexed.Clusters.back().push_back(graph.Index(r));
        }
        GraphBasedGeneratorConfiguration<int> mapped;
        static_cast<GeneratorOptions&>(mapped) = config;
        for (const auto& chain : config.Chains) {
            mapped.Chains.emplace_back(std::vector<int>{}, chain.Number, chain.IsFromFace);
            for (const auto& id : chain.Nodes)
                mapped.Chains.back().Nodes.push_back(graph.Index(id));
        }
        engine_ = std::make_unique<detail::GeneratorEngine>(std::move(indexed), std::move(mapped), recursive);
    }

public:
    explicit GraphBasedGeneratorGrid2D(const Description& level, const Config& config = {})
        : GraphBasedGeneratorGrid2D(level, config, false) {}
    virtual ~GraphBasedGeneratorGrid2D() = default;
    int64_t TimeTotal = 0;
    int IterationsCount = 0;
    GenerationStatus LastStatus = GenerationStatus::NoSolution;
    LayoutCallback OnPerturbed, OnPartialValid, OnValid;
    std::function<void(const SimulatedAnnealingEventArgs&)> OnSimulatedAnnealingEvent;

    bool IsGenerating() const { return engine_->IsGenerating(); }
    void InjectRandomGenerator(Random random) {
        if (IsGenerating() || stepping_)
            throw std::logic_error("Cannot reseed a generator during a search");
        random_ = std::move(random);
    }
    void InjectRandomGenerator(int seed) { InjectRandomGenerator(Random(seed)); }
    void SetCancellationToken(std::function<bool()> cancelled) {
        if (cancelled && earlyStopping_)
            throw std::logic_error("Cannot combine cancellation and early stopping");
        if (IsGenerating())
            throw std::logic_error("Cannot replace a cancellation token during a search");
        cancelled_ = std::move(cancelled);
    }

    // The caller owns scheduling. No background threads or retained Lua state.
    // Observers are captured for the duration of the search.
    void BeginGeneration() {
        if (IsGenerating() || stepping_)
            throw std::logic_error("Cannot re-enter the same generator");
        cancelRequested_ = false;
        detail::GeneratorCallbacks hooks;
        if (OnPerturbed)
            hooks.Perturbed = [this, callback = OnPerturbed](const auto& state) { callback(Convert(state)); };
        if (OnPartialValid)
            hooks.PartialValid = [this, callback = OnPartialValid](const auto& state) {
                callback(Convert(state));
            };
        hooks.Annealing = OnSimulatedAnnealingEvent;
        hooks.Cancelled = [this] { return cancelRequested_ || (cancelled_ && cancelled_()); };
        engine_->Begin(random_, std::move(hooks));
        IterationsCount = 0;
        TimeTotal = 0;
        LastStatus = GenerationStatus::Running;
    }
    void CancelGeneration() {
        if (!IsGenerating())
            return;
        cancelRequested_ = true;
        if (!stepping_) {
            engine_->Reset();
            LastStatus = GenerationStatus::Cancelled;
        }
    }
    // The time budget excludes time waiting between calls. It is cooperative:
    // a geometry operation or observer already in progress runs to completion.
    GenerationStep<TRoom> Step(int maxIterations, std::chrono::milliseconds timeBudget = {}) {
        if (maxIterations < 1 || timeBudget.count() < 0)
            throw std::invalid_argument("Invalid step budget");
        if (!IsGenerating() || stepping_)
            throw std::logic_error("Begin a search before stepping");
        // Release a failed search during stack unwinding, including failures
        // from user callbacks. The original exception propagates unchanged.
        struct StepGuard {
            GraphBasedGeneratorGrid2D& owner;
            bool returned = false;
            ~StepGuard() {
                if (!returned) {
                    owner.engine_->Reset();
                    owner.LastStatus = GenerationStatus::NoSolution;
                }
                owner.stepping_ = false;
            }
        } guard{*this};
        stepping_ = true;
        GenerationStep<TRoom> step;
        detail::IndexedLayout state;
        step.Done = engine_->Advance(maxIterations, timeBudget, step.Run, state);
        TimeTotal = step.Run.Time;
        IterationsCount = step.Run.Iterations;
        LastStatus = step.Run.Status;
        if (step.Run.Success) {
            step.Layout = Convert(state);
            if (OnValid)
                OnValid(step.Layout);
        }
        guard.returned = true;
        return step;
    }
    Layout GenerateLayout() {
        GeneratorRun run;
        return GenerateLayout(run);
    }
    Layout GenerateLayout(GeneratorRun& run) {
        BeginGeneration();
        for (;;) {
            auto step = Step(INT32_MAX);
            run = step.Run;
            if (step.Done)
                return std::move(step.Layout);
        }
    }
};

template <class TRoom>
class RecursiveGraphBasedGeneratorGrid2D final : public GraphBasedGeneratorGrid2D<TRoom> {
public:
    explicit RecursiveGraphBasedGeneratorGrid2D(const LevelDescriptionGrid2D<TRoom>& level,
                                                const GraphBasedGeneratorConfiguration<TRoom>& config = {})
        : GraphBasedGeneratorGrid2D<TRoom>(level, config, true) {}
};

namespace GraphBasedGenerator::Common {
using Edgar::GraphBasedGeneratorConfiguration;
}
namespace GraphBasedGenerator::Grid2D {
using Edgar::GraphBasedGeneratorGrid2D;
}
namespace GraphBasedGenerator::RecursiveGrid2D {
using Edgar::RecursiveGraphBasedGeneratorGrid2D;
}
} // namespace Edgar
