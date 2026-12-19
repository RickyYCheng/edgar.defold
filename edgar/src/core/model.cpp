// SPDX-License-Identifier: MIT
#include "model.h"
#include <cmath>

namespace Edgar::detail {

Model::Model(LevelDescriptionGrid2D<int> description, GraphBasedGeneratorConfiguration<int> config,
             bool recursive)
    : spaces_(config.DoorSocketResolver), level(std::move(description)), options(std::move(config)),
      graph(level.GetGraph()), rooms(graph.Vertices.size()), initial(rooms.size()) {
    if (rooms.empty())
        throw std::invalid_argument("Level needs at least one room");
    if (!GraphUtils::IsConnected(graph))
        throw std::invalid_argument("Level graph must be connected");
    if (level.MinimumRoomDistance < 0)
        throw std::invalid_argument("MinimumRoomDistance must be nonnegative");
    distance = std::max(level.MinimumRoomDistance, options.RoomsCanTouch ? 0 : 1);
    if (options.SimulatedAnnealingMaxBranching < 1 || options.MaxRestarts < 0 ||
        options.EarlyStopIfIterationsExceeded.value_or(0) < 0 ||
        options.EarlyStopIfTimeExceeded.value_or(std::chrono::milliseconds(0)).count() < 0)
        throw std::invalid_argument("Invalid search budget");
    for (const auto& cfg : options.SimulatedAnnealingConfiguration.GetAllConfigurations())
        if (cfg.Cycles <= 0 || cfg.TrialsPerCycle <= 0 || cfg.MaxStageTwoFailures < 0 ||
            cfg.MaxIterationsWithoutSuccess < 0)
            throw std::invalid_argument("Invalid annealing configuration");
    BuildShapes();
    BuildLinks();
    BuildChains(recursive);
    for (const auto& chain : chains)
        options.SimulatedAnnealingConfiguration.GetConfiguration(chain.Number);
}

void Model::BuildShapes() {
    int64_t sizeSum = 0;
    for (int i : graph.Vertices) {
        const auto& description = level.GetRoomDescription(i);
        auto& room = rooms[i];
        room.corridor = description.IsCorridor;
        for (const auto& t : description.RoomTemplates) {
            bool found = false;
            for (int j = 0; j < int(shapes.size()); ++j)
                if (shapes[j].RoomTemplate == t) {
                    AddDistinct(room.shapes, j);
                    found = true;
                }
            if (found)
                continue;
            for (auto& shape : spaces_.GetRoomTemplateInstances(t)) {
                for (const auto& d : shape.DoorLines)
                    if (d.Type != DoorType::Undirected)
                        directed_ = true;
                const auto& box = shape.RoomShape.BoundingRectangle;
                sizeSum += (int64_t(box.Width) + box.Height) / 2;
                room.shapes.push_back(int(shapes.size()));
                parts.push_back(GridPolygonPartitioning::GetPartitions(shape.RoomShape));
                shapes.push_back(std::move(shape));
            }
        }
    }
    averageSize = double(sizeSum / int64_t(shapes.size()));
    sigma = 10 * averageSize;
    for (const auto& constraint : level.Constraints) {
        auto& r = rooms.at(constraint.Room);
        if (r.transform)
            throw std::invalid_argument("Duplicate fixed constraint");
        if (!constraint.RoomTemplate)
            throw std::invalid_argument("Fixed constraint requires a template");
        auto it = std::find_if(r.shapes.begin(), r.shapes.end(), [&](int id) {
            return shapes[id].RoomTemplate == *constraint.RoomTemplate &&
                   Contains(shapes[id].Transformations, constraint.Transformation);
        });
        if (it == r.shapes.end())
            throw std::invalid_argument("Fixed template or transformation is not allowed");
        int id = *it;
        r.shapes = {id};
        r.transform = constraint.Transformation;
        if (constraint.Position) {
            auto outline = shapes[id].RoomTemplate.Outline.Transform(*r.transform);
            r.position = *constraint.Position + outline.BoundingRectangle.A;
            initial[constraint.Room] = {id, *r.position};
        }
    }
    for (int v : graph.Vertices)
        if (rooms[v].corridor && rooms[v].transform) {
            for (int other : graph.GetNeighbors(v))
                if (!rooms[other].position)
                    throw std::invalid_argument(
                        "A fixed corridor requires fixed positions and shapes at both ends");
        }
}

void Model::BuildLinks() {
    links.assign(rooms.size(), std::vector<Link>(rooms.size()));
    Graph directed = level.GetGraph(false, directed_);
    Graph basic = level.GetGraph(true, directed_);
    auto connect = [&](int a, int b, int corridor, const Graph& orientation) {
        Direction dir = Direction::Undirected;
        if (directed_)
            dir = orientation.HasEdge(a, b) ? Direction::FromMovingToFixed : Direction::FromFixedToMoving;
        links[a][b] = {corridor, dir};
        if (corridor >= 0 || rooms[a].corridor || !rooms[b].corridor)
            rooms[a].neighbors.push_back(b);
    };
    for (const auto& e : graph.Edges) {
        connect(e.From, e.To, Link::Direct, directed);
        connect(e.To, e.From, Link::Direct, directed);
    }
    for (int i : graph.Vertices)
        if (rooms[i].corridor) {
            auto& ends = rooms[i].neighbors;
            connect(ends[0], ends[1], i, basic);
            connect(ends[1], ends[0], i, basic);
        }
}

void Model::BuildChains(bool recursive) {
    auto basic = level.GetGraphWithoutCorridors();
    if (!options.Chains.empty()) {
        chains = options.Chains;
    } else if (recursive) {
        if (level.Clusters.empty())
            throw std::invalid_argument("Recursive generation requires clusters");
        // Each connected cluster is a subproblem. Split it into local chains,
        // keeping the earlier clusters as the fixed boundary when recursing.
        std::vector<int> seen;
        std::vector<bool> used(level.Clusters.size(), false);
        for (size_t round = 0; round < used.size(); ++round) {
            size_t selected = Missing;
            for (size_t j = 0; j < used.size() && selected == Missing; ++j)
                if (!used[j]) {
                    const auto& cluster = level.Clusters[j];
                    if (cluster.empty())
                        throw std::invalid_argument("Cluster cannot be empty");
                    if (seen.empty())
                        selected = j;
                    for (int v : cluster)
                        for (int w : graph.GetNeighbors(v))
                            if (Contains(seen, w))
                                selected = j;
                }
            if (selected == Missing)
                throw std::invalid_argument("Clusters are disconnected");
            used[selected] = true;
            const auto& cluster = level.Clusters[selected];
            std::vector<int> anchors;
            for (int v : cluster) {
                if (Contains(seen, v))
                    throw std::invalid_argument("Each room must belong to a single cluster");
                if (!rooms[v].corridor) {
                    if (initial[v])
                        AddDistinct(anchors, v);
                    for (int w : rooms[v].neighbors)
                        if (Contains(seen, w))
                            AddDistinct(anchors, v);
                }
            }
            auto local = GraphAlgorithms::GetInducedSubgraph(basic, cluster);
            if (!local.Vertices.empty()) {
                BreadthFirstChainDecomposition<int> decomp(options.ChainDecompositionConfiguration, anchors);
                for (const auto& group : decomp.GetChains(local))
                    chains.emplace_back(group.Nodes, int(chains.size()), group.IsFromFace);
            }
            for (int v : cluster) {
                if (Contains(seen, v))
                    throw std::invalid_argument("Duplicate room in cluster");
                seen.push_back(v);
            }
        }
        if (seen.size() != rooms.size())
            throw std::invalid_argument("Clusters must cover all rooms");
        // A corridor becomes placeable in the first chain containing both endpoints.
        for (int i : graph.Vertices)
            if (rooms[i].corridor) {
                size_t last = 0;
                for (int v : rooms[i].neighbors)
                    for (size_t j = 0; j < chains.size(); ++j)
                        if (Contains(chains[j].Nodes, v))
                            last = std::max(last, j);
                chains.at(last).Nodes.push_back(i);
            }
    } else {
        std::vector<int> fixed;
        std::vector<bool> walkable(rooms.size(), true);
        for (int i : graph.Vertices)
            if (initial[i]) {
                fixed.push_back(i);
                walkable[i] = false;
            }
        BreadthFirstChainDecomposition<int> bfs(options.ChainDecompositionConfiguration, fixed);
        TwoStageChainDecomposition<int> twoStage(level, bfs);
        if (fixed.empty())
            chains = twoStage.GetChains(graph);
        else {
            using Utils = ChainDecompositionGraphUtils;
            auto border = Utils::MakeBorderNodesWalkable(graph, walkable);
            for (const auto& component : Utils::GetWalkableComponents(graph, border)) {
                auto subgraph = GraphAlgorithms::GetInducedSubgraph(graph, component);
                // The interior fixed rooms are already in initial. Only the
                // walkable subgraph and its fixed border need to be searched.
                for (const auto& group : twoStage.GetChains(subgraph))
                    chains.emplace_back(group.Nodes, int(chains.size()), group.IsFromFace);
            }
        }
    }
    std::vector<int> assigned(rooms.size(), -1);
    for (size_t i = 0; i < chains.size(); ++i) {
        if (chains[i].Nodes.empty())
            throw std::invalid_argument("Chain cannot be empty");
        for (int v : chains[i].Nodes) {
            if (assigned.at(v) >= 0)
                throw std::invalid_argument("Duplicate room in chains");
            assigned[v] = int(i);
        }
    }
    for (int i : graph.Vertices) {
        if (!initial[i] && assigned[i] < 0)
            throw std::invalid_argument("Chains must cover every movable room");
        if (rooms[i].corridor && !initial[i])
            for (int v : rooms[i].neighbors)
                if (!initial[v] && assigned[v] > assigned[i])
                    throw std::invalid_argument("Corridor before its endpoints");
    }
}

const Space& Model::GetSpace(int a, int sa, int b, int sb) {
    auto link = links[a][b];
    if (link.corridor == Link::None)
        throw std::logic_error("No connection between rooms");
    Key key{sa, sb, link.corridor, link.direction};
    auto it = cache_.find(key);
    if (it != cache_.end())
        return it->second;
    Space space;
    if (link.corridor == Link::Direct) {
        space = spaces_.GetConfigurationSpace(shapes[sa], shapes[sb], link.direction);
    } else {
        std::vector<Instance> corridors;
        for (int s : rooms[link.corridor].shapes)
            corridors.push_back(shapes[s]);
        space = spaces_.GetConfigurationSpaceOverCorridors(shapes[sa], shapes[sb], corridors, link.direction);
    }
    return cache_.emplace(key, std::move(space)).first->second;
}

std::vector<int> Model::Choices(const State& state, int node, bool relax) const {
    const auto& room = rooms[node];
    if (room.corridor)
        return room.shapes;
    auto overrideMode = level.RoomTemplateRepeatModeOverride;
    if (!overrideMode)
        overrideMode = options.RepeatModeOverride;
    auto filter = [&](std::optional<Repeat> mode) {
        std::vector<int> candidates;
        for (int s : room.shapes) {
            const auto& t = shapes[s].RoomTemplate;
            auto repeat = mode ? mode : (t.RepeatMode ? t.RepeatMode : level.RoomTemplateRepeatModeDefault);
            bool allowed = true;
            if (repeat && *repeat != Repeat::AllowRepeat)
                for (int i : graph.Vertices) {
                    if (i == node || !state[i] || rooms[i].corridor)
                        continue;
                    if (t != shapes[state[i].shape].RoomTemplate)
                        continue;
                    if (*repeat == Repeat::NoRepeat || links[node][i].corridor != Link::None) {
                        allowed = false;
                        break;
                    }
                }
            if (allowed)
                candidates.push_back(s);
        }
        return candidates;
    };
    auto result = filter(overrideMode);
    if (relax && result.empty() && (!overrideMode || *overrideMode == Repeat::NoRepeat))
        result = filter(Repeat::NoImmediate);
    if (relax && result.empty())
        result = filter(Repeat::AllowRepeat);
    return result;
}

int Model::Clearance(int a, int b) const {
    return (rooms[a].corridor || rooms[b].corridor || links[a][b].corridor == Link::Direct) ? 0 : distance;
}

double Energy::Value(double sigma) const {
    // Avoid inf-inf during annealing with very large but valid integer rooms.
    return std::expm1(std::min(300.0, overlap / (sigma * 625) + move / (sigma * 50))) +
           std::expm1(std::min(300.0, corridor / (sigma * 50))) + tooClose;
}

Energy Model::PairEnergy(int a, Placement x, int b, Placement y) {
    Energy e;
    const auto& pa = parts[x.shape];
    const auto& pb = parts[y.shape];
    int clearance = Clearance(a, b);
    auto sep = Separation(pa, x.position, pb, y.position);
    if (sep < 0)
        e.overlap = double(Area(pa, x.position, pb, y.position));
    if (clearance > 0 && sep < clearance)
        e.tooClose = 1;
    int corridor = links[a][b].corridor;
    if (corridor == Link::None || (corridor == Link::Direct && e.overlap > 0))
        return e;
    if (!GetSpace(a, x.shape, b, y.shape).Contains(x.position - y.position)) {
        auto cx = shapes[x.shape].RoomShape.BoundingRectangle.Center + x.position;
        auto cy = shapes[y.shape].RoomShape.BoundingRectangle.Center + y.position;
        double penalty = std::max(1, V::ManhattanDistance(cx, cy));
        if (corridor >= 0)
            e.corridor = penalty;
        else
            e.move = penalty;
    }
    return e;
}
Energy Model::NodeEnergy(const State& state, int node, Placement x) {
    Energy result;
    for (int i : graph.Vertices)
        if (i != node && state[i])
            result.Add(PairEnergy(node, x, i, state[i]));
    return result;
}
bool Model::IsValid(const State& state, bool complete) {
    for (int i : graph.Vertices) {
        if (!state[i]) {
            if (complete)
                return false;
            continue;
        }
        if (rooms[i].corridor && !CanOpenCorridor(state, i))
            return false;
        for (int j = 0; j < i; ++j)
            if (state[j] && !PairEnergy(i, state[i], j, state[j]).Valid())
                return false;
    }
    return true;
}

bool Model::CanConnect(const Edge<int>& edge) {
    for (int a : rooms[edge.From].shapes)
        for (int b : rooms[edge.To].shapes)
            if (!GetSpace(edge.From, a, edge.To, b).Lines.empty())
                return true;
    return false;
}
} // namespace Edgar::detail
