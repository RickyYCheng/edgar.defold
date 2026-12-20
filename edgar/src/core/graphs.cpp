// SPDX-License-Identifier: MIT
#include <edgar/graphs.h>
#include "matching.h"
#include <set>

namespace Edgar::detail {
using Pair = std::pair<int, int>;
using Path = std::vector<int>;

std::vector<Pair> MaximumMatching(int left, int right, const std::vector<Pair>& edges) {
    Matching matching(left, right, edges);
    std::vector<Pair> out;
    for (int u = 0; u < left; ++u)
        if (matching.partner[u] >= 0)
            out.emplace_back(u, matching.partner[u]);
    return out;
}

namespace {
Pair Key(int a, int b) {
    return std::minmax(a, b);
}
struct Segment {
    Path contacts;
    Path path;
};

// A Demoucron embedding of a biconnected block. Grow from a single cycle by
// inserting one path in an admissible face of the most constrained segment.
struct Embedding {
    Adjacency adj;
    std::vector<bool> placed;
    std::set<Pair> drawn;
    Faces faces;

    Embedding(size_t n, const std::vector<Pair>& block) : adj(n), placed(n, false) {
        for (auto [a, b] : block) {
            adj[a].push_back(b);
            adj[b].push_back(a);
        }
    }
    void Draw(const Path& path) {
        for (int v : path)
            placed[v] = true;
        for (size_t i = 1; i < path.size(); ++i)
            drawn.insert(Key(path[i - 1], path[i]));
    }
    // Recover a path between two contacts using only an undrawn component.
    Path Join(int start, int goal, const std::vector<bool>& component) const {
        Path queue{start}, parent(adj.size(), -1);
        parent[start] = start;
        for (size_t i = 0; i < queue.size(); ++i) {
            int u = queue[i];
            for (int v : adj[u]) {
                if (v == goal && u != start) {
                    Path p{goal};
                    for (; u != start; u = parent[u])
                        p.push_back(u);
                    p.push_back(start);
                    std::reverse(p.begin(), p.end());
                    return p;
                }
                if (component[v] && parent[v] < 0 && v != goal) {
                    queue.push_back(v);
                    parent[v] = u;
                }
            }
        }
        return {};
    }
    std::vector<Segment> Segments() const {
        std::vector<Segment> segments;
        std::vector<bool> seen = placed;
        for (int v = 0; v < int(adj.size()); ++v) {
            if (adj[v].empty())
                continue;
            if (placed[v]) {
                for (int w : adj[v])
                    if (v < w && placed[w] && !drawn.count({v, w}))
                        segments.push_back({{v, w}, {v, w}});
            } else if (!seen[v]) {
                Path component{v}, contacts;
                std::vector<bool> inside(adj.size(), false);
                seen[v] = inside[v] = true;
                for (size_t i = 0; i < component.size(); ++i) {
                    for (int w : adj[component[i]]) {
                        if (placed[w])
                            AddDistinct(contacts, w);
                        else if (!seen[w]) {
                            component.push_back(w);
                            seen[w] = inside[w] = true;
                        }
                    }
                }
                if (contacts.size() < 2)
                    throw std::logic_error("Incomplete biconnected block");
                segments.push_back({contacts, Join(contacts[0], contacts[1], inside)});
            }
        }
        return segments;
    }
    void Split(size_t face, const Path& path) {
        auto& boundary = faces[face];
        size_t a = IndexOf(boundary, path.front()), b = IndexOf(boundary, path.back());
        Path first = path, second(path.rbegin(), path.rend());
        for (size_t i = (b + 1) % boundary.size(); i != a; i = (i + 1) % boundary.size())
            first.push_back(boundary[i]);
        for (size_t i = (a + 1) % boundary.size(); i != b; i = (i + 1) % boundary.size())
            second.push_back(boundary[i]);
        boundary = std::move(first);
        faces.push_back(std::move(second));
        Draw(path);
    }
    bool Build(const std::vector<Pair>& edges) {
        auto [a, b] = edges.front();
        if (edges.size() == 1) {
            faces.push_back({a, b});
            return true;
        }
        auto cycle = Join(a, b, std::vector<bool>(adj.size(), true));
        if (cycle.empty())
            throw std::logic_error("Block has no cycle");
        Draw(cycle);
        drawn.insert(Key(a, b));
        faces.push_back(cycle);
        faces.emplace_back(cycle.rbegin(), cycle.rend());
        while (drawn.size() < edges.size()) {
            auto segments = Segments();
            size_t bestCount = faces.size() + 1, chosen = 0;
            const Segment* best = nullptr;
            for (const auto& s : segments) {
                size_t count = 0, face = 0;
                for (size_t i = 0; i < faces.size(); ++i) {
                    if (std::all_of(s.contacts.begin(), s.contacts.end(),
                                    [&](int v) { return Contains(faces[i], v); })) {
                        if (!count)
                            face = i;
                        ++count;
                    }
                }
                if (!count)
                    return false;
                if (count < bestCount) {
                    bestCount = count;
                    chosen = face;
                    best = &s;
                }
            }
            if (!best || best->path.empty())
                throw std::logic_error("Embedding made no progress");
            Split(chosen, best->path);
        }
        return true;
    }
};
} // namespace

bool PlanarFaces(const Adjacency& graph, Faces& faces) {
    faces.clear();
    const int n = int(graph.size());
    if (!n)
        return true;
    int time = 0;
    Path in(n, -1), low(n, -1);
    std::vector<Pair> edges;
    std::vector<std::vector<Pair>> blocks;
    auto visit = [&](auto&& dfs, int u, int parent) -> void {
        in[u] = low[u] = time++;
        for (int v : graph[u]) {
            if (v == parent || v == u)
                continue;
            if (in[v] < 0) {
                size_t start = edges.size();
                edges.emplace_back(u, v);
                dfs(dfs, v, u);
                low[u] = std::min(low[u], low[v]);
                if (low[v] >= in[u]) {
                    blocks.emplace_back(edges.begin() + start, edges.end());
                    edges.resize(start);
                }
            } else if (in[v] < in[u]) {
                edges.emplace_back(u, v);
                low[u] = std::min(low[u], in[v]);
            }
        }
    };
    // Reverse Tarjan's block order so a child shares at most one vertex with
    // the current drawing. Splice its outer face at that articulation point.
    for (int root = 0; root < n; ++root) {
        if (in[root] >= 0)
            continue;
        blocks.clear();
        visit(visit, root, -1);
        if (blocks.empty()) {
            if (faces.empty())
                faces.emplace_back();
            faces.front().push_back(root);
        }
        for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
            int articulation = it->front().first;
            Embedding drawing(graph.size(), *it);
            if (!drawing.Build(*it))
                return false;
            auto& added = drawing.faces;
            if (faces.empty())
                faces.emplace_back();
            size_t target = 0;
            for (size_t i = 0; i < faces.size(); ++i)
                if (Contains(faces[i], articulation)) {
                    target = i;
                    break;
                }
            for (size_t i = 0; i < added.size(); ++i)
                if (Contains(added[i], articulation)) {
                    std::swap(added[0], added[i]);
                    break;
                }
            auto& outer = added[0];
            auto pos = std::find(outer.begin(), outer.end(), articulation);
            if (pos != outer.end())
                std::rotate(outer.begin(), pos, outer.end());
            for (int v : outer)
                AddDistinct(faces[target], v);
            for (size_t i = 1; i < added.size(); ++i)
                faces.push_back(std::move(added[i]));
        }
    }
    return true;
}
} // namespace Edgar::detail
