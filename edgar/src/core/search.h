// SPDX-License-Identifier: MIT
#pragma once
#include "model.h"

namespace Edgar::detail {

// One run owns the backtracking stack. It can be resumed on the same thread
// with a fresh per-frame budget, even partway through the corridor pass.
class Search {
    using Clock = std::chrono::steady_clock;
    using AnnealingEvent = SimulatedAnnealingEventType;
    struct Frame;
    enum class Action { Continue, Descend, Backtrack };
    Model& model_;
    Random& rng_;
    GeneratorCallbacks hooks_;
    GeneratorRun run_;
    Clock::time_point sliceStart_;
    Clock::duration elapsed_{};
    std::vector<std::unique_ptr<Frame>> stack_;
    bool stopped_ = false;
    bool repeatFailure_ = false;
    bool initialized_ = false;
    size_t edge_ = 0;
    bool Stop();
    bool Tick();
    void Notify(const State& state, bool valid);
    void Event(AnnealingEvent type, int chain, int layouts, int previous);
    std::vector<int> ShuffledShapes(const State& state, int node, bool perturb = false);
    Space Positions(const State& state, int node, int shape, bool requireAll, int& satisfied);
    Space CollisionFree(const State& state, int node, int shape, const Space& candidates);
    bool Perturb(const State& state, const std::vector<int>& movable, int& node, Placement& candidate);
    bool Different(const State& a, const State& b) const;
    bool Next(IndexedLayout& result);

public:
    Search(Model& model, Random& rng, GeneratorCallbacks hooks);
    ~Search();
    bool Advance(int maxIterations, std::chrono::milliseconds budget, GeneratorRun& run,
                 IndexedLayout& result);
};
} // namespace Edgar::detail
