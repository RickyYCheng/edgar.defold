// SPDX-License-Identifier: MIT
#include "search.h"
#include <cmath>
#include <limits>

namespace Edgar::detail {
namespace {
// A single perturbation affects only pairs incident to the changed room.
// Keep the raw terms per room so the nonlinear energy function is applied
// after adding/removing pair contributions, as in BasicEnergyUpdater.
class EnergyState {
    Model& model_;
    std::vector<Energy> data_;

public:
    double value = 0;
    bool valid = true;
    EnergyState(Model& model, const State& state) : model_(model), data_(state.size()) {
        for (int i : model_.graph.Vertices)
            if (state[i]) {
                for (int j = 0; j < i; ++j)
                    if (state[j]) {
                        auto e = model_.PairEnergy(i, state[i], j, state[j]);
                        data_[i].Add(e);
                        data_[j].Add(e);
                    }
            }
        Sum();
    }
    void ReplaceWith(EnergyState&& other) {
        data_ = std::move(other.data_);
        value = other.value;
        valid = other.valid;
    }
    void Sum() {
        value = 0;
        valid = true;
        for (const auto& e : data_) {
            if (!e.Valid()) {
                valid = false;
                value += e.Value(model_.sigma);
            }
        }
    }
    void Replace(State& state, int node, Placement next) {
        Placement before = state[node];
        data_[node] = {};
        for (int j : model_.graph.Vertices)
            if (j != node && state[j]) {
                auto oldPair = model_.PairEnergy(node, before, j, state[j]);
                auto newPair = model_.PairEnergy(node, next, j, state[j]);
                data_[j].Add(oldPair, -1);
                data_[j].Add(newPair);
                data_[node].Add(newPair);
            }
        state[node] = next;
        Sum();
    }
};
bool Restart(int failures, Random& random) {
    return (failures > 8 && !random.Next(2)) || (failures > 6 && !random.Next(3)) ||
           (failures > 4 && !random.Next(5)) || (failures > 2 && !random.Next(7));
}
} // namespace

bool Search::Stop() {
    if (stopped_)
        return true;
    const auto& opts = model_.options;
    if (hooks_.Cancelled && hooks_.Cancelled())
        run_.Status = GenerationStatus::Cancelled;
    else if (opts.EarlyStopIfTimeExceeded &&
             elapsed_ + (Clock::now() - sliceStart_) >= *opts.EarlyStopIfTimeExceeded)
        run_.Status = GenerationStatus::TimeLimit;
    else
        return false;
    return stopped_ = true;
}
bool Search::Tick() {
    if (Stop())
        return false;
    if (run_.Iterations >= model_.options.EarlyStopIfIterationsExceeded.value_or(100000)) {
        run_.Status = GenerationStatus::IterationLimit;
        stopped_ = true;
        return false;
    }
    ++run_.Iterations;
    return true;
}
void Search::Notify(const State& state, bool valid) {
    const auto& callback = valid ? hooks_.PartialValid : hooks_.Perturbed;
    if (callback) {
        // Inspection must not advance the search's random stream.
        auto snapshot = rng_;
        callback(model_.Convert(state, valid, snapshot));
    }
}
void Search::Event(AnnealingEvent type, int chain, int layouts, int previous) {
    if (hooks_.Annealing)
        hooks_.Annealing({type, run_.Iterations - previous, run_.Iterations, layouts, chain,
                          type != AnnealingEvent::StageTwoFailure});
}

// An explicit continuation for a chain. The parent stays alive while a
// candidate is being tried in a child, so rejection can resume annealing at
// the exact trial (including its energy delta and its RNG state).
struct Search::Frame {
    enum class Phase {
        Start,
        Insert,
        TryShape,
        Evaluate,
        Branch,
        Hall,
        StartCooling,
        Cycle,
        Trial,
        Accept,
        End
    };
    struct HallCursor {
        std::vector<int> shapes;
        size_t next = 0;
        std::vector<V> positions;
        size_t point = 0;
    };
    Search& search;
    Model& model;
    Random& rng;
    const Chain<int>& chain;
    const SimulatedAnnealingConfiguration& settings;
    State base, current, complete;
    std::vector<State> generated;
    std::vector<int> movable, corridors;
    std::vector<HallCursor> halls;
    size_t depth = 0;
    int previous, stageTwoFailures = 0, attempt = 0;
    bool greedyOnly;
    Phase phase = Phase::Start, resume = Phase::Start;
    // Greedy insertion can yield between template shapes.
    size_t insertion = 0, shapeIndex = 0;
    int placed = 0;
    std::vector<int> shapes;
    Placement choice;
    double best = 0;
    // Trial state is needed even while a valid candidate is being explored.
    std::optional<EnergyState> energy, next;
    double temperature = 0, ratio = 1, averageDelta = 0;
    int failures = 0, accepted = 1, cycle = 0, trial = 0, node = -1;
    size_t countBefore = 0;
    Placement before;

    Frame(Search& owner, size_t i, const State& state)
        : search(owner), model(owner.model_), rng(owner.rng_), chain(model.chains.at(i)),
          settings(model.options.SimulatedAnnealingConfiguration.GetConfiguration(chain.Number)), base(state),
          previous(owner.run_.Iterations), greedyOnly(!chain.IsFromFace && settings.HandleTreesGreedily) {
        for (int v : chain.Nodes)
            if (!base[v])
                (model.rooms[v].corridor ? corridors : movable).push_back(v);
    }
    bool Finished() const {
        return int(generated.size()) >= model.options.SimulatedAnnealingMaxBranching ||
               stageTwoFailures > settings.MaxStageTwoFailures;
    }
    void Event(AnnealingEvent type) { search.Event(type, chain.Number, int(generated.size()), previous); }
    void Insert(int id) {
        auto regionSatisfies = 0;
        auto region = search.Positions(current, node, id, false, regionSatisfies);
        if (!regionSatisfies)
            return;
        if (regionSatisfies == placed) {
            auto valid = search.CollisionFree(current, node, id, region);
            if (!valid.Lines.empty()) {
                choice = {id, valid.GetRandomPosition(rng)};
                shapeIndex = shapes.size();
                return;
            }
        }
        // If no perfect insertion exists, start annealing from the cheapest
        // partial intersection sampled along the candidate lines.
        for (V p : region.ShuffleAndSamplePositions(20, rng)) {
            Placement candidate{id, p};
            double value = model.NodeEnergy(current, node, candidate).Value(model.sigma);
            if (value < best) {
                choice = candidate;
                best = value;
            }
        }
    }
    void StageTwoFailure() {
        ++stageTwoFailures;
        Event(AnnealingEvent::StageTwoFailure);
        phase = resume;
    }
    Action Hall() {
        if (depth == corridors.size()) {
            phase = resume;
            if (!model.IsValid(complete)) {
                StageTwoFailure();
                return Action::Continue;
            }
            generated.push_back(complete);
            search.Notify(complete, true);
            Event(AnnealingEvent::LayoutGenerated);
            previous = search.run_.Iterations;
            stageTwoFailures = 0;
            return Action::Descend;
        }
        int v = corridors[depth];
        if (depth == halls.size()) {
            if (!search.Tick())
                return Action::Continue;
            halls.emplace_back();
            halls.back().shapes = search.ShuffledShapes(complete, v);
        }
        auto& h = halls[depth];
        if (h.point < h.positions.size()) {
            complete[v] = {h.shapes[h.next - 1], h.positions[h.point++]};
            if (model.CanOpenCorridor(complete, v))
                ++depth;
            else
                complete[v] = {};
        } else if (h.next < h.shapes.size()) {
            int shape = h.shapes[h.next++];
            int satisfied = 0;
            auto candidate = search.Positions(complete, v, shape, true, satisfied);
            if (satisfied == 2) {
                auto valid = search.CollisionFree(complete, v, shape, candidate);
                h.positions = valid.ShuffleAndSamplePositions(20, rng);
                h.point = 0;
            }
        } else {
            halls.pop_back();
            if (depth == 0)
                StageTwoFailure();
            else
                complete[corridors[--depth]] = {};
        }
        return Action::Continue;
    }
    Action Advance() {
        switch (phase) {
            case Phase::Start:
                if (movable.empty() && corridors.empty()) {
                    phase = Phase::End;
                    complete = base;
                    return Action::Descend;
                }
                if (Finished() || attempt++ >= (greedyOnly ? 2 : 1)) {
                    Event(AnnealingEvent::OutOfIterations);
                    return Action::Backtrack;
                }
                current = base;
                insertion = 0;
                phase = Phase::Insert;
                break;
            case Phase::Insert:
                if (insertion == movable.size()) {
                    search.Notify(current, false);
                    phase = Phase::Evaluate;
                    break;
                }
                if (!search.Tick())
                    break;
                node = movable[insertion++];
                shapes = search.ShuffledShapes(current, node);
                if (shapes.empty()) {
                    phase = Phase::Start;
                    break;
                }
                placed = 0;
                for (int v : model.rooms[node].neighbors)
                    if (current[v])
                        ++placed;
                choice = {shapes.front(), {}};
                best = std::numeric_limits<double>::infinity();
                shapeIndex = placed ? 0 : shapes.size();
                phase = Phase::TryShape;
                break;
            case Phase::TryShape:
                if (shapeIndex < shapes.size())
                    Insert(shapes[shapeIndex++]);
                if (shapeIndex == shapes.size()) {
                    current[node] = choice;
                    phase = Phase::Insert;
                }
                break;
            case Phase::Evaluate:
                energy.emplace(model, current);
                resume = Phase::StartCooling;
                phase = energy->valid ? Phase::Branch : resume;
                break;
            case Phase::Branch:
                for (const auto& seen : generated)
                    if (!search.Different(current, seen)) {
                        phase = resume;
                        return Action::Continue;
                    }
                complete = current;
                depth = 0;
                halls.clear();
                phase = Phase::Hall;
                break;
            case Phase::Hall:
                return Hall();
            case Phase::StartCooling: {
                if (greedyOnly || movable.empty() || Finished()) {
                    phase = Phase::Start;
                    break;
                }
                // Geometric cooling from acceptance probabilities 0.2 to 0.01.
                temperature = -1 / std::log(0.2);
                const double target = -1 / std::log(0.01);
                ratio =
                    settings.Cycles == 1 ? 1.0 : std::pow(target / temperature, 1.0 / (settings.Cycles - 1));
                averageDelta = 0;
                failures = cycle = 0;
                accepted = 1;
                phase = Phase::Cycle;
                break;
            }
            case Phase::Cycle:
                if (cycle++ >= settings.Cycles || Finished()) {
                    phase = Phase::Start;
                    break;
                }
                if (Restart(failures, rng)) {
                    Event(AnnealingEvent::RandomRestart);
                    return Action::Backtrack;
                }
                if (search.run_.Iterations - previous > settings.MaxIterationsWithoutSuccess) {
                    phase = Phase::Start;
                    break;
                }
                countBefore = generated.size();
                trial = 0;
                phase = Phase::Trial;
                break;
            case Phase::Trial: {
                if (trial++ >= settings.TrialsPerCycle || Finished()) {
                    if (generated.size() == countBefore)
                        ++failures;
                    temperature *= ratio;
                    phase = Phase::Cycle;
                    break;
                }
                if (!search.Tick())
                    break;
                Placement proposed;
                if (!search.Perturb(current, movable, node, proposed))
                    break;
                before = current[node];
                next.emplace(*energy);
                next->Replace(current, node, proposed);
                search.Notify(current, false);
                resume = Phase::Accept;
                phase = next->valid ? Phase::Branch : resume;
                break;
            }
            case Phase::Accept: {
                double delta = next->value - energy->value;
                double change = std::abs(delta);
                if (averageDelta == 0 && change > 0)
                    averageDelta = change * 15;
                if (delta <= 0 || rng.NextDouble() < std::exp(-delta / (averageDelta * temperature))) {
                    ++accepted;
                    averageDelta += (change - averageDelta) / accepted;
                    energy->ReplaceWith(std::move(*next));
                } else
                    current[node] = before;
                next.reset();
                phase = Phase::Trial;
                break;
            }
            case Phase::End:
                return Action::Backtrack;
        }
        return Action::Continue;
    }
};

Search::Search(Model& model, Random& rng, GeneratorCallbacks hooks)
    : model_(model), rng_(rng), hooks_(std::move(hooks)) {
    run_.Status = GenerationStatus::Running;
}
Search::~Search() = default;

bool Search::Next(IndexedLayout& result) {
    auto success = [&](const State& state) {
        result = model_.Convert(state, true, rng_);
        run_.Status = GenerationStatus::Success;
        run_.Success = true;
        return true;
    };
    if (!initialized_) {
        if (!model_.IsValid(model_.initial))
            return true;
        initialized_ = true;
        return false;
    }
    if (edge_ < model_.graph.Edges.size())
        return !model_.CanConnect(model_.graph.Edges[edge_++]);
    if (stack_.empty()) {
        if (!run_.Restarts && model_.options.ThrowIfRepeatModeNotSatisfied) {
            for (int node : model_.graph.Vertices)
                if (model_.initial[node] && model_.Choices(model_.initial, node, false).empty())
                    throw NoSuitableShapeForRoomException("Fixed rooms violate template repeat constraints");
        }
        if (model_.chains.empty())
            return success(model_.initial);
        stack_.push_back(std::make_unique<Frame>(*this, 0, model_.initial));
    }
    auto& frame = *stack_.back();
    switch (frame.Advance()) {
        case Action::Continue:
            break;
        case Action::Descend:
            if (Stop())
                return true;
            if (stack_.size() == model_.chains.size()) {
                if (model_.IsValid(frame.complete, true))
                    return success(frame.complete);
            } else {
                stack_.push_back(std::make_unique<Frame>(*this, stack_.size(), frame.complete));
            }
            break;
        case Action::Backtrack:
            stack_.pop_back();
            if (stack_.empty()) {
                if (run_.Restarts == model_.options.MaxRestarts)
                    return true;
                ++run_.Restarts;
            }
            break;
    }
    return false;
}

bool Search::Advance(int maxIterations, std::chrono::milliseconds budget, GeneratorRun& run,
                     IndexedLayout& result) {
    int before = run_.Iterations;
    sliceStart_ = Clock::now();
    bool done = false;
    do {
        done = Stop() || Next(result) || stopped_;
        if (done || run_.Iterations - before >= maxIterations)
            break;
    } while (!budget.count() || Clock::now() - sliceStart_ < budget);
    elapsed_ += Clock::now() - sliceStart_;
    run_.Time = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed_).count();
    if (done && run_.Status == GenerationStatus::Running) {
        run_.Status = GenerationStatus::NoSolution;
        if (repeatFailure_ && model_.options.ThrowIfRepeatModeNotSatisfied)
            throw NoSuitableShapeForRoomException("No available template satisfies the repeat constraints");
    }
    run = run_;
    return done;
}

struct GeneratorEngine::Impl : Model {
    using Model::Model;
    std::unique_ptr<Search> search;
};
GeneratorEngine::GeneratorEngine(LevelDescriptionGrid2D<int> level,
                                 GraphBasedGeneratorConfiguration<int> config, bool recursive)
    : impl_(std::make_unique<Impl>(std::move(level), std::move(config), recursive)) {}
GeneratorEngine::~GeneratorEngine() = default;
void GeneratorEngine::Begin(Random& rng, GeneratorCallbacks callbacks) {
    impl_->search = std::make_unique<Search>(*impl_, rng, std::move(callbacks));
}
bool GeneratorEngine::Advance(int maxIterations, std::chrono::milliseconds timeBudget, GeneratorRun& run,
                              IndexedLayout& result) {
    if (!impl_->search)
        throw std::logic_error("No active search");
    bool done = impl_->search->Advance(maxIterations, timeBudget, run, result);
    if (done)
        Reset();
    return done;
}
bool GeneratorEngine::IsGenerating() const {
    return bool(impl_->search);
}
void GeneratorEngine::Reset() {
    impl_->search.reset();
}
} // namespace Edgar::detail
