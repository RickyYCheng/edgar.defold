// SPDX-License-Identifier: MIT
#include "search.h"

namespace Edgar::detail {

std::vector<int> Search::ShuffledShapes(const State& state, int node, bool perturb) {
    auto ids = model_.Choices(state, node, !model_.options.ThrowIfRepeatModeNotSatisfied && !perturb);
    if (ids.empty() && !perturb)
        repeatFailure_ = true;
    rng_.Shuffle(ids);
    if (ids.size() < 2)
        return ids;
    // Sample templates first, then one of their unique transformations. This
    // gives each template total weight 1, irrespective of its symmetry group.
    std::vector<int> representatives;
    for (int id : ids) {
        if (std::none_of(representatives.begin(), representatives.end(), [&](int other) {
                return model_.shapes[id].RoomTemplate == model_.shapes[other].RoomTemplate;
            }))
            representatives.push_back(id);
    }
    rng_.Shuffle(representatives);
    for (int id : ids)
        AddDistinct(representatives, id);
    return representatives;
}

Space Search::Positions(const State& state, int node, int shape, bool requireAll, int& satisfied) {
    std::vector<Space> regions;
    satisfied = 0;
    for (int other : model_.rooms[node].neighbors) {
        if (!state[other])
            continue;
        const auto& space = model_.GetSpace(node, shape, other, state[other].shape);
        if (space.Lines.empty() && requireAll)
            return {};
        Space region;
        region.Lines.reserve(space.Lines.size());
        for (auto line : space.Lines)
            region.Lines.push_back(line + state[other].position);
        regions.push_back(std::move(region));
    }
    if (regions.empty())
        return {};
    if (regions.size() == 1) {
        satisfied = regions.front().Lines.empty() ? 0 : 1;
        return std::move(regions.front());
    }
    rng_.Shuffle(regions);
    auto lines = regions.front().Lines;
    for (size_t k = 1; k < regions.size() && !lines.empty(); ++k)
        lines = OrthogonalLineIntersection::GetIntersections(lines, regions[k].Lines);
    if (!lines.empty()) {
        satisfied = int(regions.size());
        return {std::move(lines), {}};
    }
    if (requireAll)
        return {};
    return ConfigurationSpacesGrid2D::GetMaximumIntersection(regions, satisfied);
}

Space Search::CollisionFree(const State& state, int node, int shape, const Space& candidates) {
    Space result;
    for (const auto& line : candidates.Lines) {
        Intervals ranges;
        for (int b : model_.graph.Vertices) {
            if (b == node || !state[b])
                continue;
            if (model_.options.OptimizeCorridorConstraints && model_.rooms[node].corridor &&
                model_.links[node][b].corridor == Link::Direct)
                continue;
            auto blocked = Blocked(model_.parts[shape], model_.parts[state[b].shape], line, state[b].position,
                                   model_.Clearance(node, b));
            ranges.insert(ranges.end(), blocked.begin(), blocked.end());
        }
        auto valid = Subtract(line, Merge(std::move(ranges)));
        result.Lines.insert(result.Lines.end(), valid.begin(), valid.end());
    }
    return result;
}

bool Search::Perturb(const State& state, const std::vector<int>& movable, int& node, Placement& candidate) {
    const bool changeShape = rng_.NextDouble() < 0.4;
    std::vector<int> eligible;
    if (changeShape) {
        for (int n : movable)
            if (model_.rooms[n].shapes.size() > 1)
                eligible.push_back(n);
    }
    node = eligible.empty() ? movable[rng_.Index(movable.size())] : eligible[rng_.Index(eligible.size())];
    candidate = state[node];
    if (eligible.empty()) {
        int satisfied = 0;
        auto region = Positions(state, node, candidate.shape, false, satisfied);
        if (satisfied) {
            candidate.position = region.GetRandomPosition(rng_);
            return !(candidate == state[node]);
        }
    }
    auto shapes = ShuffledShapes(state, node, true);
    for (int id : shapes)
        if (id != candidate.shape) {
            candidate.shape = id;
            return true;
        }
    return false;
}

bool Search::Different(const State& a, const State& b) const {
    double difference = 0;
    for (int i : model_.graph.Vertices) {
        if (!a[i] || !b[i])
            continue;
        V ca = model_.shapes[a[i].shape].RoomShape.BoundingRectangle.Center + a[i].position;
        V cb = model_.shapes[b[i].shape].RoomShape.BoundingRectangle.Center + b[i].position;
        double d = 5.0 * V::ManhattanDistance(ca, cb) / model_.averageSize;
        difference += d * d * (a[i].shape == b[i].shape ? 1 : 4);
    }
    return 0.4 * difference >= double(a.size());
}
} // namespace Edgar::detail
