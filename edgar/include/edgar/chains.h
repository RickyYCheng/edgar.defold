// SPDX-License-Identifier: MIT
#pragma once
#include <edgar/level.h>
#include <map>

namespace Edgar {
enum class TreeComponentStrategy { BreadthFirst, DepthFirst };
struct ChainDecompositionConfiguration {
    int MaxTreeSize = 8;
    bool MergeSmallChains = true;
    bool StartTreeWithMultipleVertices = true;
    Edgar::TreeComponentStrategy TreeComponentStrategy = Edgar::TreeComponentStrategy::BreadthFirst;
    bool PreferSmallCycles = true;
    ChainDecompositionConfiguration SmartClone() const { return *this; }
};
template <class T> struct Chain {
    std::vector<T> Nodes;
    int Number;
    bool IsFromFace;
    Chain(std::vector<T> nodes, int number, bool isFromFace = false)
        : Nodes(std::move(nodes)), Number(number), IsFromFace(isFromFace) {}
};

struct ChainDecompositionGraphUtils {
    template <class T> using Graph = UndirectedAdjacencyListGraph<T>;
    template <class T, class Flags>
    static Flags MakeBorderNodesWalkable(const Graph<T>& g, const Flags& walkable) {
        Flags result = walkable;
        for (const auto& v : g.Vertices)
            for (const auto& n : g.GetNeighbors(v))
                if (walkable.at(n)) {
                    result[v] = true;
                    break;
                }
        return result;
    }
    template <class T, class Flags>
    static std::vector<T> GetReachableNodes(const Graph<T>& g, const T& start, const Flags& walkable) {
        if (!walkable.at(start))
            return {};
        std::vector<T> queue{start};
        for (size_t i = 0; i < queue.size(); ++i)
            for (const auto& n : g.GetNeighbors(queue[i]))
                if (walkable.at(n))
                    detail::AddDistinct(queue, n);
        return queue;
    }
    template <class T, class Flags>
    static std::vector<std::vector<T>> GetWalkableComponents(const Graph<T>& g, const Flags& walkable) {
        std::vector<std::vector<T>> components;
        std::vector<T> seen;
        for (const auto& v : g.Vertices) {
            if (detail::Contains(seen, v) || !walkable.at(v))
                continue;
            components.push_back(GetReachableNodes(g, v, walkable));
            const auto& component = components.back();
            seen.insert(seen.end(), component.begin(), component.end());
        }
        return components;
    }
};

namespace detail {
std::vector<Chain<int>> Decompose(const UndirectedAdjacencyListGraph<int>& graph,
                                  const ChainDecompositionConfiguration& config,
                                  const std::vector<int>& fixed);
}

template <class T> class BreadthFirstChainDecomposition {
    ChainDecompositionConfiguration config_;
    std::vector<T> fixed_;

public:
    explicit BreadthFirstChainDecomposition(ChainDecompositionConfiguration config = {},
                                            std::vector<T> fixed = {})
        : config_(config), fixed_(std::move(fixed)) {}
    std::vector<Chain<T>> GetChains(const UndirectedAdjacencyListGraph<T>& graph) const {
        IntGraph<T> indexed(graph);
        std::vector<int> fixed;
        for (const auto& v : fixed_)
            if (detail::Contains(graph.Vertices, v))
                fixed.push_back(indexed.GetVertexAlias(v));
        std::vector<Chain<T>> result;
        for (const auto& c : detail::Decompose(indexed, config_, fixed)) {
            std::vector<T> nodes;
            for (int v : c.Nodes)
                nodes.push_back(indexed.GetOriginalVertex(v));
            result.emplace_back(std::move(nodes), c.Number, c.IsFromFace);
        }
        return result;
    }
};

template <class T> class TwoStageChainDecomposition {
    LevelDescriptionGrid2D<T> level_;
    BreadthFirstChainDecomposition<T> decomposition_;

public:
    TwoStageChainDecomposition(const LevelDescriptionGrid2D<T>& level,
                               BreadthFirstChainDecomposition<T> decomposition)
        : level_(level), decomposition_(std::move(decomposition)) {}
    std::vector<Chain<T>> GetChains(const UndirectedAdjacencyListGraph<T>& graph) const {
        auto basic = GraphAlgorithms::GetInducedSubgraph(level_.GetGraphWithoutCorridors(), graph.Vertices);
        auto result = decomposition_.GetChains(basic);
        std::vector<T> seen;
        for (auto& chain : result) {
            seen.insert(seen.end(), chain.Nodes.begin(), chain.Nodes.end());
            for (const auto& v : graph.Vertices) {
                if (!level_.GetRoomDescription(v).IsCorridor || detail::Contains(seen, v))
                    continue;
                const auto& ends = graph.GetNeighbors(v);
                if (ends.size() == 2 && detail::Contains(seen, ends[0]) && detail::Contains(seen, ends[1])) {
                    chain.Nodes.push_back(v);
                    seen.push_back(v);
                }
            }
        }
        if (seen.size() != graph.Vertices.size())
            throw std::invalid_argument("Unassigned corridor");
        return result;
    }
};
namespace GraphBasedGenerator::Common::ChainDecomposition {
using Edgar::BreadthFirstChainDecomposition;
using Edgar::Chain;
using Edgar::ChainDecompositionGraphUtils;
using Edgar::TwoStageChainDecomposition;
} // namespace GraphBasedGenerator::Common::ChainDecomposition
} // namespace Edgar
