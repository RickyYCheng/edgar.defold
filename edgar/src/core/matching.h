// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <queue>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Edgar::detail {

// Vertices [0, left) and [left, left+right) form the two sides of the graph.
// The last unsuccessful BFS gives the alternating forest for Konig's theorem.
class Matching {
    int left_, shortest_;
    std::vector<std::vector<int>> neighbors_;
    std::vector<int> level_;
    bool BreadthFirst() {
        std::queue<int> queue;
        std::fill(level_.begin(), level_.end(), -1);
        shortest_ = int(level_.size()) + 1;
        for (int u = 0; u < left_; ++u) {
            if (partner[u] < 0) {
                level_[u] = 0;
                queue.push(u);
            }
        }
        while (!queue.empty()) {
            int u = queue.front();
            queue.pop();
            if (level_[u] >= shortest_)
                continue;
            for (int v : neighbors_[u]) {
                level_[v] = level_[u] + 1;
                int w = partner[v];
                if (w < 0)
                    shortest_ = level_[v];
                else if (level_[w] < 0) {
                    level_[w] = level_[v];
                    queue.push(w);
                }
            }
        }
        return shortest_ <= int(level_.size());
    }
    bool Augment(int u) {
        for (int v : neighbors_[u]) {
            int next = partner[v];
            if (next < 0 ? level_[u] + 1 == shortest_ : level_[next] == level_[u] + 1 && Augment(next)) {
                partner[u] = v;
                partner[v] = u;
                return true;
            }
        }
        level_[u] = -1;
        return false;
    }

public:
    std::vector<int> partner;
    Matching(int left, int right, const std::vector<std::pair<int, int>>& edges) : left_(left) {
        if (left < 0 || right < 0 || right >= 2147483647 - left)
            throw std::invalid_argument("Invalid bipartite vertex counts");
        neighbors_.resize(left);
        partner.assign(left + right, -1);
        level_.resize(left + right);
        for (auto [u, v] : edges) {
            if (u < 0 || u >= left || v < left || v >= left + right)
                throw std::invalid_argument("Edge does not cross the bipartition");
            neighbors_[u].push_back(v);
        }
        while (BreadthFirst()) {
            for (int u = 0; u < left_; ++u)
                if (partner[u] < 0)
                    Augment(u);
        }
    }
    bool InCover(int v) const { return (v < left_) == (level_[v] == -1); }
};
} // namespace Edgar::detail
