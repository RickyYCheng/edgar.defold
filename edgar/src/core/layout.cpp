// SPDX-License-Identifier: MIT
#include "model.h"

namespace Edgar::detail {
namespace {
struct DoorChoice {
    const ConfigurationSpaceSourceGrid2D* source;
    int lo, hi;
    size_t Count() const { return size_t(hi - lo) + 1; }
};
using Choices = std::vector<DoorChoice>;

// If the two start ranges have lengths a and b, translation index k permits
// max(0,k-b)..min(a,k) on the fixed side. Keep intervals even for long walls.
Choices Available(Model& model, const State& state, int fixed, int moving) {
    auto a = state[fixed], b = state[moving];
    const auto& space = model.GetSpace(moving, b.shape, fixed, a.shape);
    Choices choices;
    for (const auto& source : space.ReverseDoors) {
        int k = source.ConfigurationSpaceLine.Contains(b.position - a.position);
        if (k < 0)
            continue;
        int lo = std::max(0, k - source.OtherDoorLine.Line.Length);
        int hi = std::min(source.DoorLine.Line.Length, k);
        if (hi >= lo)
            choices.push_back({&source, lo, hi});
    }
    return choices;
}

// A corridor is fixed in both sets of choices. A distinct range on another
// wall can still force a zero-width door onto the very same corner.
Choices WithExit(const Choices& entry, const Choices& exits) {
    Choices result;
    for (auto a : entry) {
        const auto& door = a.source->DoorLine;
        std::optional<V> blocked;
        bool all = false;
        for (auto b : exits) {
            const auto& exit = b.source->DoorLine;
            if (door == exit)
                continue;
            if (door.Length || exit.Length || b.lo != b.hi) {
                all = true;
                break;
            }
            V point = exit.Line.GetNthPoint(b.lo);
            if (blocked && *blocked != point) {
                all = true;
                break;
            }
            blocked = point;
        }
        if (all)
            result.push_back(a);
        else if (blocked) {
            int n = door.Line.Contains(*blocked);
            if (n < a.lo || n > a.hi)
                result.push_back(a);
            else {
                if (n > a.lo)
                    result.push_back({a.source, a.lo, n - 1});
                if (n < a.hi)
                    result.push_back({a.source, n + 1, a.hi});
            }
        }
    }
    return result;
}

DoorChoice Select(const Choices& choices, Random& random, bool reverse) {
    size_t total = 0;
    for (const auto& c : choices)
        total += c.Count();
    if (!total)
        throw std::logic_error("Valid placement has no matching door");
    size_t index = random.Index(total);
    for (auto c : choices) {
        if (index >= c.Count()) {
            index -= c.Count();
            continue;
        }
        int n = reverse ? c.hi - int(index) : c.lo + int(index);
        return {c.source, n, n};
    }
    throw std::logic_error("Invalid door choice");
}
} // namespace

bool Model::CanOpenCorridor(const State& state, int corridor) {
    const auto& ends = rooms[corridor].neighbors;
    if (!state[ends[0]] || !state[ends[1]])
        return true;
    return !WithExit(Available(*this, state, corridor, ends[0]), Available(*this, state, corridor, ends[1]))
                .empty();
}

IndexedLayout Model::Convert(const State& state, bool addDoors, Random& random) {
    IndexedLayout result;
    result.reserve(rooms.size());
    std::vector<size_t> index(rooms.size(), Missing);
    for (int i : graph.Vertices) {
        if (!state[i])
            continue;
        const Instance& shape = shapes.at(state[i].shape);
        Transform t = rooms[i].transform ? *rooms[i].transform
                                         : shape.Transformations[random.Index(shape.Transformations.size())];
        auto outline = shape.RoomTemplate.Outline.Transform(t);
        auto offset = outline.BoundingRectangle.A - shape.RoomShape.BoundingRectangle.A;
        const auto& templates = level.GetRoomDescription(i).RoomTemplates;
        size_t templateIndex = IndexOf(templates, shape.RoomTemplate);
        if (templateIndex == Missing)
            throw std::logic_error("Invalid room template");
        index[i] = result.size();
        result.push_back({i, int(templateIndex), state[i].position - offset, t, {}});
    }
    if (!addDoors)
        return result;
    std::vector<std::optional<DoorChoice>> used(rooms.size());
    for (const auto& edge : graph.Edges) {
        int a = edge.From, b = edge.To;
        if (!state[a] || !state[b])
            continue;
        // Express both ports in the corridor's coordinates, independent of
        // input edge order. Preserve sampling direction for the reversed edge.
        bool reverse = rooms[b].corridor;
        if (reverse)
            std::swap(a, b);
        auto choices = Available(*this, state, a, b);
        if (rooms[a].corridor) {
            const auto& ends = rooms[a].neighbors;
            int other = ends[0] == b ? ends[1] : ends[0];
            if (used[a])
                choices = WithExit(choices, {*used[a]});
            else if (state[other])
                choices = WithExit(choices, Available(*this, state, a, other));
        }
        auto selected = Select(choices, random, reverse);
        if (rooms[a].corridor)
            used[a] = selected;
        const auto& entry = selected.source->DoorLine;
        const auto& exit = selected.source->OtherDoorLine;
        V start = entry.Line.GetNthPoint(selected.lo) + state[a].position;
        V end = start + entry.Line.GetDirectionVector() * entry.Length;
        auto& roomA = result[index[a]];
        auto& roomB = result[index[b]];
        Line lineA(start - roomA.Position, end - roomA.Position, entry.Line.GetDirection());
        Line lineB(end - roomB.Position, start - roomB.Position, exit.Line.GetDirection());
        roomA.Doors.push_back({a, b, lineA, entry.DoorSocket, entry.Type});
        roomB.Doors.push_back({b, a, lineB, exit.DoorSocket, exit.Type});
    }
    return result;
}
} // namespace Edgar::detail
