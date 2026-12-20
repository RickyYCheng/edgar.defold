// SPDX-License-Identifier: MIT
#include "test.h"
#include <edgar/graphs.h>
#include <set>
using namespace Edgar;
using G = UndirectedAdjacencyListGraph<int>;
using A = GraphAlgorithms;

TEST(Graph_AddVertexAndEdge) {
    UndirectedAdjacencyListGraph<std::string> g;
    g.AddVertex("start");
    g.AddVertex("end");
    g.AddEdge("start", "end");
    CHECK(!g.IsDirected && g.VerticesCount == 2 && g.Edges.size() == 1);
    CHECK(g.HasEdge("start", "end") && g.HasEdge("end", "start"));
    CHECK(g.GetNeighbors("start") == g.GetNeighbours("start"));
    THROWS(g.AddVertex("start"));
    THROWS(g.AddEdge("end", "start"));
    THROWS(g.AddEdge("start", "unknown"));
    IntGraph<std::string> aliases(g);
    CHECK(aliases.GetOriginalVertex(1) == "end" && aliases.GetVertexAlias("start") == 0);
    CHECK(aliases.HasEdge(1, 0));
    THROWS(aliases.GetOriginalVertex(2));
    THROWS(aliases.GetVertexAlias("boss"));
    THROWS(aliases.AddVertex("end"));
    THROWS(aliases.AddEdge("end", "start"));
    BagOfEdgesGraph<int> directed;
    directed.AddVerticesRange(1, 2);
    directed.AddEdge(2, 1);
    CHECK(directed.IsDirected && !directed.HasEdge(1, 2) && directed.HasEdge(2, 1));
    CHECK(directed.GetNeighbors(1) == std::vector<int>{2});
}
TEST(Graph_ShortestPathsAndBridges) {
    G g;
    g.AddVerticesRange(0, 20);
    for (int i = 1; i < 20; ++i)
        g.AddEdge(i - 1, i);
    CHECK(A::GetShortestPath(g, 0, 0) == std::vector<int>{0});
    CHECK(A::GetShortestPath(g, 0, 3) == std::vector<int>{0, 1, 2, 3});
    CHECK(A::FindBridges(g).size() == 19);
    CHECK(A::OrderNodesByDFSDistance(g, {4}, {4, 5, 6, 7}) == std::vector<int>{4, 5, 6, 7});
    g.AddEdge(19, 0);
    CHECK(A::GetShortestPath(g, 10, 14) == std::vector<int>{10, 11, 12, 13, 14});
    CHECK(A::GetShortestPath(g, {6, 10}, 14) == std::vector<int>{10, 11, 12, 13, 14});
    CHECK(A::FindBridges(g).empty());
    auto sub = A::GetInducedSubgraph(g, {0, 1, 2, 15});
    CHECK(sub.Edges.size() == 2);
    CHECK(A::GetShortestPath(sub, 1, 15).empty());
    G tree;
    tree.AddVerticesRange(0, 7);
    for (int i = 0; i < 4; ++i)
        tree.AddEdge(i, i + 1);
    tree.AddEdge(2, 5);
    tree.AddEdge(5, 6);
    auto path = A::GetShortestMultiPath(tree, {0, 4, 6});
    std::sort(path.begin(), path.end());
    CHECK(path == tree.Vertices);
    tree.AddVerticesRange(7, 4);
    tree.AddEdge(4, 7);
    for (int i = 7; i < 10; ++i)
        tree.AddEdge(i, i + 1);
    tree.AddEdge(10, 6);
    CHECK(A::GetShortestMultiPath(tree, {0, 4, 6}).size() == 7);
    tree.AddEdge(5, 7);
    CHECK(A::GetShortestMultiPath(tree, {0, 4, 7}).size() == 6);
    THROWS(A::GetShortestMultiPath(tree, {}));
    THROWS(A::GetShortestMultiPath(tree, {0, 1, 2, 3}));
}
TEST(Graph_BipartiteMatching) {
    for (int n : {1, 4, 5}) {
        G g;
        g.AddVerticesRange(0, n + 6);
        CHECK(BipartiteCheck<int>::IsBipartite(g));
        for (int i = 0; i < n; ++i)
            for (int j = n; j < n + 6; ++j)
                g.AddEdge(i, j);
        CHECK(BipartiteCheck<int>::IsBipartite(g));
        auto m = HopcroftKarp<int>::GetMaximumMatching(g);
        CHECK(int(m.size()) == n);
        std::set<int> used;
        for (auto e : m) {
            CHECK(g.HasEdge(e.From, e.To));
            CHECK(used.insert(e.From).second && used.insert(e.To).second);
        }
        g.AddEdge(n, n + 1);
        CHECK(!BipartiteCheck<int>::IsBipartite(g));
        THROWS(HopcroftKarp<int>::GetMaximumMatching(g));
    }
}
TEST(Graph_FacesAndConnectivity) {
    G g;
    CHECK(GraphUtils::IsConnected(g) && GraphUtils::IsPlanar(g));
    g.AddVerticesRange(0, 3);
    g.AddEdge(0, 1);
    g.AddEdge(1, 2);
    g.AddEdge(2, 0);
    CHECK(GraphUtils::IsConnected(g));
    auto faces = GraphUtils::GetPlanarFaces(g);
    CHECK(faces.size() == 2 && faces[0].size() == 3 && faces[1].size() == 3);
    g.AddVerticesRange(3, 2);
    CHECK(!GraphUtils::IsConnected(g));
    g.AddEdge(1, 3);
    g.AddEdge(3, 4);
    g.AddEdge(4, 1);
    faces = GraphUtils::GetPlanarFaces(g);
    for (auto& f : faces)
        std::sort(f.begin(), f.end());
    std::sort(faces.begin(), faces.end());
    CHECK(faces == std::vector<std::vector<int>>{{0, 1, 2}, {0, 1, 2, 3, 4}, {1, 3, 4}});
    G k5, k33;
    k5.AddVerticesRange(0, 5);
    k33.AddVerticesRange(0, 6);
    for (int i = 0; i < 5; ++i)
        for (int j = i + 1; j < 5; ++j)
            k5.AddEdge(i, j);
    for (int i = 0; i < 3; ++i)
        for (int j = 3; j < 6; ++j)
            k33.AddEdge(i, j);
    CHECK(!GraphUtils::IsPlanar(k5) && !GraphUtils::IsPlanar(k33));
    THROWS(GraphUtils::GetPlanarFaces(k5));
    THROWS(GraphUtils::GetPlanarFaces(k33));
}
TEST(Graph_AllSixVertexGraphs) {
    // Aggregate of all negative cases from Edgar dev 45e4b299 GraphUtils.IsPlanar.
    int64_t count = 0, sum = 0, squares = 0;
    for (int mask = 0; mask < 32768; ++mask) {
        G g;
        g.AddVerticesRange(0, 6);
        int bit = 0;
        for (int a = 0; a < 6; ++a)
            for (int b = a + 1; b < 6; ++b, ++bit)
                if (mask & (1 << bit))
                    g.AddEdge(a, b);
        if (!GraphUtils::IsPlanar(g)) {
            ++count;
            sum += mask;
            squares += int64_t(mask) * mask;
        } else if (GraphUtils::IsConnected(g)) {
            CHECK(GraphUtils::GetPlanarFaces(g).size() == g.Edges.size() - 4);
        }
    }
    CHECK(count == 697 && sum == 17694180 && squares == 486569311768LL);
}
