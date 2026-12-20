// SPDX-License-Identifier: MIT
#include <edgar/chains.h>
#include <deque>

namespace Edgar::detail {

std::vector<Chain<int>> Decompose(const UndirectedAdjacencyListGraph<int>& graph,
                                  const ChainDecompositionConfiguration& config,
                                  const std::vector<int>& fixed) {
    if (config.MaxTreeSize < 1)
        throw std::invalid_argument("MaxTreeSize must be positive");
    if (!GraphUtils::IsConnected(graph))
        throw std::invalid_argument("Level graph must be connected");
    if (graph.Vertices.empty())
        return {};
    auto faces = GraphUtils::GetPlanarFaces(graph);
    if (!faces.empty()) {
        auto largest = std::max_element(faces.begin(), faces.end(),
                                        [](const auto& a, const auto& b) { return a.size() < b.size(); });
        faces.erase(largest);
    }
    const auto adj = graph.IndexedNeighbors();
    std::vector<Chain<int>> chains;
    std::vector<int> covered(graph.VerticesCount, -1);
    size_t count = 0;
    auto add = [&](std::vector<int> nodes, bool fromFace) {
        if (nodes.empty())
            throw std::logic_error("Empty chain");
        for (int node : nodes) {
            if (covered[node] >= 0)
                throw std::logic_error("Duplicate room in chain decomposition");
            covered[node] = int(chains.size());
            ++count;
        }
        chains.emplace_back(std::move(nodes), int(chains.size()), fromFace);
    };
    if (!fixed.empty()) {
        // Start at the fixed anchors. All moving nodes on paths between the
        // anchors must remain adjustable together during the first evolution.
        auto roots = fixed.size() <= 3 ? GraphAlgorithms::GetShortestMultiPath(graph, fixed) : fixed;
        add(GraphAlgorithms::OrderNodesByDFSDistance(graph, std::move(roots)), true);
    }

    while (count < covered.size()) {
        std::vector<int> face;
        std::vector<bool> onFace(covered.size(), false);
        for (const auto& outline : faces) {
            bool adjacent = count == 0;
            std::vector<int> remaining;
            for (int node : outline) {
                if (covered[node] >= 0) {
                    adjacent = true;
                    continue;
                }
                onFace[node] = true;
                remaining.push_back(node);
                for (int v : adj[node])
                    if (covered[v] >= 0)
                        adjacent = true;
            }
            if (!remaining.empty() && adjacent &&
                (face.empty() || (config.PreferSmallCycles ? remaining.size() < face.size()
                                                           : remaining.size() > face.size())))
                face = std::move(remaining);
        }
        if (!face.empty()) {
            // Insert vertices adjacent to the existing layout first.
            std::vector<int> order;
            while (!face.empty()) {
                auto best = face.begin();
                int priority = INT32_MAX;
                for (auto it = face.begin(); it != face.end(); ++it) {
                    for (int neighbor : adj[*it]) {
                        size_t i = IndexOf(order, neighbor);
                        int score = covered[neighbor] >= 0 ? -1 : (i == Missing ? INT32_MAX : int(i));
                        if (score < priority) {
                            priority = score;
                            best = it;
                        }
                    }
                }
                order.push_back(*best);
                face.erase(best);
            }
            add(std::move(order), true);
            continue;
        }
        struct Tree {
            int parent;
            std::vector<int> nodes;
        };
        std::vector<Tree> candidates;
        std::vector<bool> reserved(covered.size(), false);
        auto expand = [&](std::vector<int> starts, int parent) {
            std::deque<int> todo;
            std::vector<int> tree;
            auto append = [&](int v) {
                if (!reserved[v] && covered[v] < 0 && int(tree.size()) < config.MaxTreeSize) {
                    todo.push_back(v);
                    tree.push_back(v);
                    reserved[v] = true;
                }
            };
            for (int v : starts)
                append(v);
            while (!todo.empty() && int(tree.size()) < config.MaxTreeSize) {
                int u;
                if (config.TreeComponentStrategy == TreeComponentStrategy::BreadthFirst) {
                    u = todo.front();
                    todo.pop_front();
                } else {
                    u = todo.back();
                    todo.pop_back();
                }
                if (!onFace[u])
                    for (int v : adj[u])
                        append(v);
            }
            if (!tree.empty())
                candidates.push_back({parent, std::move(tree)});
        };
        if (!count) {
            auto first = std::find_if(graph.Vertices.begin(), graph.Vertices.end(),
                                      [&](int v) { return adj[v].size() <= 1; });
            if (first == graph.Vertices.end())
                throw std::logic_error("No starting vertex for tree");
            expand({*first}, -1);
        } else {
            for (const auto& c : chains)
                for (int node : c.Nodes) {
                    if (config.StartTreeWithMultipleVertices)
                        expand(adj[node], c.Number);
                    else
                        for (int v : adj[node])
                            expand({v}, c.Number);
                }
        }
        if (candidates.empty())
            throw std::logic_error("Unreachable room");
        std::stable_sort(candidates.begin(), candidates.end(), [](const Tree& a, const Tree& b) {
            return a.parent != b.parent ? a.parent < b.parent : a.nodes.size() > b.nodes.size();
        });
        auto next = std::move(candidates.front().nodes);
        if (config.MergeSmallChains)
            for (size_t i = 1; i < candidates.size(); ++i) {
                const auto& other = candidates[i].nodes;
                if (next.size() + other.size() <= size_t(config.MaxTreeSize))
                    next.insert(next.end(), other.begin(), other.end());
            }
        add(std::move(next), false);
    }
    return chains;
}
} // namespace Edgar::detail
