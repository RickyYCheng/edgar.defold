// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <queue>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Edgar {
template <class T> struct Edge {
    T From, To;
    Edge(const T& a, const T& b) : From(a), To(b) {}
    bool operator==(const Edge& b) const { return From == b.From && To == b.To; }
};

namespace detail {
inline constexpr size_t Missing = static_cast<size_t>(-1);
template <class T> size_t IndexOf(const std::vector<T>& values, const T& value) {
    const auto it = std::find(values.begin(), values.end(), value);
    return it == values.end() ? Missing : size_t(it - values.begin());
}
template <class T> bool Contains(const std::vector<T>& values, const T& value) {
    return IndexOf(values, value) != Missing;
}
template <class T> void AddDistinct(std::vector<T>& list, const T& v) {
    if (!Contains(list, v))
        list.push_back(v);
}
using Adjacency = std::vector<std::vector<int>>;
using Faces = std::vector<std::vector<int>>;
bool PlanarFaces(const Adjacency& graph, Faces& faces);
std::vector<std::pair<int, int>> MaximumMatching(int left, int right,
                                                 const std::vector<std::pair<int, int>>& edges);
} // namespace detail

// Both graph views enumerate incident neighbors. Only HasEdge and Edges carry
// orientation in the directed view, matching BagOfEdgesGraph in Edgar.
template <class T> class UndirectedAdjacencyListGraph {
    std::vector<std::vector<T>> neighbors_;

public:
    bool IsDirected;
    int VerticesCount = 0;
    std::vector<T> Vertices;
    std::vector<Edge<T>> Edges;

    explicit UndirectedAdjacencyListGraph(bool directed = false) : IsDirected(directed) {}
    int Index(const T& vertex) const {
        size_t index = detail::IndexOf(Vertices, vertex);
        if (index == detail::Missing)
            throw std::invalid_argument("Unknown graph vertex");
        return int(index);
    }
    void AddVertex(const T& vertex) {
        if (detail::Contains(Vertices, vertex))
            throw std::invalid_argument("Duplicate vertex");
        Vertices.push_back(vertex);
        neighbors_.emplace_back();
        ++VerticesCount;
    }
    void AddVerticesRange(int start, int count) {
        for (int i = 0; i < count; ++i)
            AddVertex(start + i);
    }
    void AddEdge(const T& from, const T& to) {
        int a = Index(from), b = Index(to);
        if (HasEdge(from, to))
            throw std::invalid_argument("Duplicate edge");
        Edges.emplace_back(from, to);
        detail::AddDistinct(neighbors_[a], to);
        detail::AddDistinct(neighbors_[b], from);
    }
    const std::vector<T>& GetNeighbors(const T& vertex) const { return neighbors_[Index(vertex)]; }
    const std::vector<T>& GetNeighbours(const T& vertex) const { return GetNeighbors(vertex); }
    bool HasEdge(const T& from, const T& to) const {
        if (IsDirected)
            return detail::Contains(Edges, Edge<T>(from, to));
        return detail::Contains(GetNeighbors(from), to);
    }
    detail::Adjacency IndexedNeighbors() const {
        detail::Adjacency out(Vertices.size());
        for (int i = 0; i < VerticesCount; ++i)
            for (const T& w : neighbors_[i])
                out[i].push_back(Index(w));
        return out;
    }
};
template <class T> struct BagOfEdgesGraph : UndirectedAdjacencyListGraph<T> {
    BagOfEdgesGraph() : UndirectedAdjacencyListGraph<T>(true) {}
};

template <class T> class IntGraph : public UndirectedAdjacencyListGraph<int> {
    using Base = UndirectedAdjacencyListGraph<int>;
    std::vector<T> originals_;

public:
    IntGraph() = default;
    explicit IntGraph(const UndirectedAdjacencyListGraph<T>& g) : Base(g.IsDirected) {
        for (const auto& room : g.Vertices)
            AddVertex(room);
        for (const auto& e : g.Edges)
            AddEdge(e.From, e.To);
    }
    void AddVertex(const T& v) {
        if (detail::Contains(originals_, v))
            throw std::invalid_argument("Duplicate vertex");
        Base::AddVertex(int(originals_.size()));
        originals_.push_back(v);
    }
    void AddEdge(const T& a, const T& b) { Base::AddEdge(GetVertexAlias(a), GetVertexAlias(b)); }
    const T& GetOriginalVertex(int index) const { return originals_.at(index); }
    int GetVertexAlias(const T& v) const {
        size_t i = detail::IndexOf(originals_, v);
        if (i == detail::Missing)
            throw std::invalid_argument("Unknown vertex");
        return int(i);
    }
};

struct GraphAlgorithms {
    template <class T> using Graph = UndirectedAdjacencyListGraph<T>;

    // The upstream method has DFS in its name, but orders by a breadth-first queue.
    template <class T>
    static std::vector<T> OrderNodesByDFSDistance(const Graph<T>& g, std::vector<T> starts,
                                                  const std::vector<T>& nodes) {
        for (size_t i = 0; i < starts.size(); ++i)
            for (const auto& v : g.GetNeighbors(starts[i]))
                if (detail::Contains(nodes, v))
                    detail::AddDistinct(starts, v);
        return starts;
    }
    template <class T>
    static std::vector<T> OrderNodesByDFSDistance(const Graph<T>& g, std::vector<T> starts) {
        return OrderNodesByDFSDistance(g, std::move(starts), g.Vertices);
    }
    template <class T> static Graph<T> GetInducedSubgraph(const Graph<T>& g, const std::vector<T>& nodes) {
        Graph<T> out(g.IsDirected);
        for (const auto& v : g.Vertices)
            if (detail::Contains(nodes, v))
                out.AddVertex(v);
        for (const auto& e : g.Edges)
            if (detail::Contains(nodes, e.From) && detail::Contains(nodes, e.To))
                out.AddEdge(e.From, e.To);
        return out;
    }
    template <class T>
    static std::vector<T> GetShortestPath(const Graph<T>& g, const std::vector<T>& starts, const T& goal) {
        std::vector<int> parent(g.VerticesCount, -1);
        std::queue<int> q;
        for (const auto& s : starts) {
            int v = g.Index(s);
            q.push(v);
            parent[v] = v;
        }
        int dest = g.Index(goal);
        while (!q.empty() && parent[dest] < 0) {
            int u = q.front();
            q.pop();
            for (const auto& item : g.GetNeighbors(g.Vertices[u])) {
                int v = g.Index(item);
                if (parent[v] >= 0)
                    continue;
                parent[v] = u;
                q.push(v);
            }
        }
        std::vector<T> path;
        if (parent[dest] < 0)
            return path;
        for (int v = dest;; v = parent[v]) {
            path.push_back(g.Vertices[v]);
            if (v == parent[v])
                break;
        }
        std::reverse(path.begin(), path.end());
        return path;
    }
    template <class T>
    static std::vector<T> GetShortestPath(const Graph<T>& g, const T& start, const T& goal) {
        return GetShortestPath(g, std::vector<T>{start}, goal);
    }
    template <class T>
    static std::vector<T> GetShortestMultiPath(const Graph<T>& g, const std::vector<T>& starts) {
        if (starts.empty() || starts.size() > 3)
            throw std::invalid_argument("Expected 1 to 3 start vertices");
        if (starts.size() == 1)
            return starts;
        if (starts.size() == 2)
            return GetShortestPath(g, starts[0], starts[1]);
        std::vector<T> best;
        for (const auto& middle : g.Vertices) {
            std::vector<T> path;
            for (const auto& s : starts) {
                auto part = GetShortestPath(g, s, middle);
                if (part.empty()) {
                    path.clear();
                    break;
                }
                for (const auto& v : part)
                    detail::AddDistinct(path, v);
            }
            if (!path.empty() && (best.empty() || path.size() < best.size()))
                best = std::move(path);
        }
        return best;
    }
    template <class T> static std::vector<Edge<T>> FindBridges(const Graph<T>& g) {
        std::vector<Edge<T>> result;
        auto adj = g.IndexedNeighbors();
        std::vector<int> seen(g.VerticesCount, -1), low(g.VerticesCount);
        int timer = 0;
        auto dfs = [&](auto&& visit, int u, int parent) -> void {
            seen[u] = low[u] = timer++;
            for (int v : adj[u]) {
                if (v == parent)
                    continue;
                if (seen[v] >= 0)
                    low[u] = std::min(low[u], seen[v]);
                else {
                    visit(visit, v, u);
                    low[u] = std::min(low[u], low[v]);
                    if (low[v] > seen[u])
                        result.emplace_back(g.Vertices[v], g.Vertices[u]);
                }
            }
        };
        for (int i = 0; i < g.VerticesCount; ++i)
            if (seen[i] < 0)
                dfs(dfs, i, -1);
        return result;
    }
};

template <class T> struct BipartiteCheck {
    using Parts = std::pair<std::vector<T>, std::vector<T>>;
    static bool IsBipartite(const UndirectedAdjacencyListGraph<T>& g, Parts& parts) {
        parts = {};
        auto adj = g.IndexedNeighbors();
        std::vector<int> color(g.VerticesCount, -1);
        for (int root = 0; root < g.VerticesCount; ++root) {
            if (color[root] >= 0)
                continue;
            std::queue<int> q;
            q.push(root);
            color[root] = 0;
            while (!q.empty()) {
                int u = q.front();
                q.pop();
                for (int v : adj[u]) {
                    if (color[v] == color[u])
                        return false;
                    if (color[v] < 0) {
                        q.push(v);
                        color[v] = 1 - color[u];
                    }
                }
            }
        }
        for (int i = 0; i < g.VerticesCount; ++i)
            (color[i] ? parts.second : parts.first).push_back(g.Vertices[i]);
        return true;
    }
    static bool IsBipartite(const UndirectedAdjacencyListGraph<T>& g) {
        Parts parts;
        return IsBipartite(g, parts);
    }
};

template <class T> struct HopcroftKarp {
    static std::vector<Edge<T>> GetMaximumMatching(const UndirectedAdjacencyListGraph<T>& g) {
        typename BipartiteCheck<T>::Parts sides;
        if (!BipartiteCheck<T>::IsBipartite(g, sides))
            throw std::invalid_argument("Expected bipartite graph");
        int left = int(sides.first.size()), right = int(sides.second.size());
        std::vector<std::pair<int, int>> edges;
        for (int i = 0; i < left; ++i)
            for (const auto& v : g.GetNeighbors(sides.first[i]))
                edges.emplace_back(i, left + int(detail::IndexOf(sides.second, v)));
        std::vector<Edge<T>> matching;
        for (auto [a, b] : detail::MaximumMatching(left, right, edges))
            matching.emplace_back(sides.first[a], sides.second[b - left]);
        return matching;
    }
};

struct GraphUtils {
    template <class T> static bool IsConnected(const UndirectedAdjacencyListGraph<T>& g) {
        if (g.IsDirected)
            throw std::invalid_argument("Expected undirected graph");
        return g.Vertices.empty() ||
               GraphAlgorithms::OrderNodesByDFSDistance(g, {g.Vertices.front()}).size() == g.Vertices.size();
    }
    template <class T> static bool IsPlanar(const UndirectedAdjacencyListGraph<T>& g) {
        if (g.IsDirected)
            throw std::invalid_argument("Expected undirected graph");
        detail::Faces faces;
        return detail::PlanarFaces(g.IndexedNeighbors(), faces);
    }
    template <class T>
    static std::vector<std::vector<T>> GetPlanarFaces(const UndirectedAdjacencyListGraph<T>& g) {
        if (g.IsDirected)
            throw std::invalid_argument("Expected undirected graph");
        detail::Faces faces;
        if (!detail::PlanarFaces(g.IndexedNeighbors(), faces))
            throw std::invalid_argument("Graph is not planar");
        std::vector<std::vector<T>> out;
        for (const auto& face : faces) {
            out.emplace_back();
            for (int i : face)
                detail::AddDistinct(out.back(), g.Vertices[i]);
        }
        return out;
    }
};

namespace Graphs {
using Edgar::BagOfEdgesGraph;
using Edgar::Edge;
using Edgar::GraphAlgorithms;
using Edgar::IntGraph;
using Edgar::UndirectedAdjacencyListGraph;
} // namespace Graphs
} // namespace Edgar
