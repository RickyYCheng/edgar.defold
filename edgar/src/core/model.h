// SPDX-License-Identifier: MIT
#pragma once
#include <edgar/generator.h>
#include "overlap.h"
#include <map>
#include <tuple>

namespace Edgar::detail {
using V = Vector2Int;
using Line = OrthogonalLineGrid2D;
using Transform = TransformationGrid2D;
using Instance = RoomTemplateInstanceGrid2D;
using Direction = ConfigurationSpaceDirection;
using Space = ConfigurationSpaceGrid2D;
using Repeat = RoomTemplateRepeatMode;
using Graph = UndirectedAdjacencyListGraph<int>;

struct Placement {
    int shape = -1;
    V position;
    explicit operator bool() const { return shape >= 0; }
    bool operator==(const Placement& b) const { return shape == b.shape && position == b.position; }
};
using State = std::vector<Placement>;

struct RoomData {
    bool corridor = false;
    std::vector<int> shapes;
    std::optional<Transform> transform;
    std::optional<V> position; // normalized outline's lower left
    std::vector<int> neighbors;
};
struct Link {
    static constexpr int None = -2, Direct = -1;
    int corridor = None;
    Direction direction = Direction::Undirected;
};

struct Energy {
    double overlap = 0, move = 0, corridor = 0;
    int tooClose = 0;
    bool Valid() const { return !overlap && !move && !corridor && !tooClose; }
    double Value(double sigma) const;
    void Add(const Energy& b, int sign = 1) {
        overlap += sign * b.overlap;
        move += sign * b.move;
        corridor += sign * b.corridor;
        tooClose += sign * b.tooClose;
    }
};

// Indexed graph and normalized geometry live for the lifetime of the generator.
// Per-run positions, budgets, RNG and events never leak into the geometry cache.
class Model {
    using Key = std::tuple<int, int, int, Direction>;
    ConfigurationSpacesGenerator spaces_;
    std::map<Key, Space> cache_;
    bool directed_ = false;
    void BuildShapes();
    void BuildLinks();
    void BuildChains(bool recursive);

public:
    LevelDescriptionGrid2D<int> level;
    GraphBasedGeneratorConfiguration<int> options;
    Graph graph;
    std::vector<RoomData> rooms;
    std::vector<Instance> shapes;
    std::vector<Rectangles> parts;
    std::vector<std::vector<Link>> links;
    std::vector<Chain<int>> chains;
    int distance = 0;
    double averageSize = 1;
    double sigma = 10;
    State initial;

    Model(LevelDescriptionGrid2D<int> level, GraphBasedGeneratorConfiguration<int> config, bool recursive);
    const Space& GetSpace(int a, int shapeA, int b, int shapeB);
    std::vector<int> Choices(const State& state, int node, bool allowRelaxation) const;
    int Clearance(int a, int b) const;
    Energy PairEnergy(int a, Placement x, int b, Placement y);
    Energy NodeEnergy(const State& state, int node, Placement x);
    bool CanOpenCorridor(const State& state, int corridor);
    bool IsValid(const State& state, bool complete = false);
    IndexedLayout Convert(const State& state, bool addDoors, Random& rng);
    bool CanConnect(const Edge<int>& edge);
};
} // namespace Edgar::detail
