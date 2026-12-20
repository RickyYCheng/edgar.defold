// SPDX-License-Identifier: MIT
#pragma once

#include <edgar/doors.h>
#include <edgar/random.h>

namespace Edgar {
enum class ConfigurationSpaceDirection { FromFixedToMoving, FromMovingToFixed, Undirected };

struct RoomTemplateInstanceGrid2D {
    RoomTemplateGrid2D RoomTemplate;
    PolygonGrid2D RoomShape;
    DoorLinesGrid2D DoorLines;
    std::vector<TransformationGrid2D> Transformations;
};

struct ConfigurationSpaceSourceGrid2D {
    OrthogonalLineGrid2D ConfigurationSpaceLine;
    DoorLineGrid2D DoorLine;      // Fixed room
    DoorLineGrid2D OtherDoorLine; // Moving room
};

struct ConfigurationSpaceGrid2D {
    std::vector<OrthogonalLineGrid2D> Lines;
    std::vector<ConfigurationSpaceSourceGrid2D> ReverseDoors;
    bool Contains(Vector2Int position) const;
    Vector2Int GetRandomPosition(Random& random) const;
    std::vector<Vector2Int> ShuffleAndSamplePositions(int maxPointsPerLine, Random& random) const;
};

class ConfigurationSpacesGenerator {
    using Mode = IDoorModeGrid2D;
    using Instance = RoomTemplateInstanceGrid2D;
    using Poly = PolygonGrid2D;
    using Direction = ConfigurationSpaceDirection;
    using Space = ConfigurationSpaceGrid2D;
    using Offsets = std::optional<std::vector<int>>;
    std::shared_ptr<const IDoorSocketResolver> resolver_;

public:
    explicit ConfigurationSpacesGenerator(std::shared_ptr<const IDoorSocketResolver> resolver = {});
    static std::vector<Instance> GetRoomTemplateInstances(const RoomTemplateGrid2D& roomTemplate);

    Space GetConfigurationSpace(const Poly& moving, const Mode& movingMode, const Poly& fixed,
                                const Mode& fixedMode, Offsets offsets = {}) const;
    Space GetConfigurationSpace(const Poly& moving, const Mode& movingMode, const Poly& fixed,
                                const Mode& fixedMode, Direction direction, Offsets offsets = {}) const;
    Space GetConfigurationSpace(const Instance& moving, const Instance& fixed,
                                Direction direction = Direction::Undirected, Offsets offsets = {}) const;
    Space GetConfigurationSpace(const Instance& moving, const Instance& fixed, Offsets offsets) const;
    Space GetConfigurationSpace(const Poly& moving, const DoorLinesGrid2D& movingDoors, const Poly& fixed,
                                const DoorLinesGrid2D& fixedDoors,
                                Direction direction = Direction::Undirected, Offsets offsets = {}) const;

    Space GetConfigurationSpaceOverCorridor(const Poly& moving, const Mode& movingMode, const Poly& fixed,
                                            const Mode& fixedMode, const Poly& corridor,
                                            const Mode& corridorMode,
                                            Direction direction = Direction::Undirected) const;
    Space GetConfigurationSpaceOverCorridor(const Poly& moving, const DoorLinesGrid2D& movingDoors,
                                            const Poly& fixed, const DoorLinesGrid2D& fixedDoors,
                                            const Poly& corridor, const DoorLinesGrid2D& corridorDoors,
                                            Direction direction = Direction::Undirected) const;
    Space GetConfigurationSpaceOverCorridors(const Instance& moving, const Instance& fixed,
                                             const std::vector<Instance>& corridors,
                                             Direction direction = Direction::Undirected) const;
};

using DirectedConfigurationSpacesGenerator = ConfigurationSpacesGenerator;

struct ConfigurationSpacesGrid2D {
    static bool HaveValidPosition(const ConfigurationSpaceGrid2D& space, Vector2Int moving,
                                  Vector2Int fixed) {
        return space.Contains(moving - fixed);
    }
    // Each space is translated by its fixed room's position first.
    static ConfigurationSpaceGrid2D
    GetMaximumIntersection(const std::vector<ConfigurationSpaceGrid2D>& spaces, int& configurationsSatisfied);
};

namespace GraphBasedGenerator::Grid2D::Internal {
using Edgar::ConfigurationSpaceDirection;
using Edgar::ConfigurationSpaceGrid2D;
using Edgar::ConfigurationSpacesGenerator;
using Edgar::ConfigurationSpacesGrid2D;
using Edgar::ConfigurationSpaceSourceGrid2D;
using Edgar::DirectedConfigurationSpacesGenerator;
using Edgar::RoomTemplateInstanceGrid2D;
} // namespace GraphBasedGenerator::Grid2D::Internal
} // namespace Edgar
