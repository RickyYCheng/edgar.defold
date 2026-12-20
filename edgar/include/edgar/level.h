// SPDX-License-Identifier: MIT
#pragma once
#include <edgar/doors.h>
#include <edgar/graphs.h>

namespace Edgar {

template <class TRoom> struct FixedConfigurationConstraint {
    TRoom Room;
    std::optional<Vector2Int> Position;
    std::optional<RoomTemplateGrid2D> RoomTemplate;
    TransformationGrid2D Transformation = TransformationGrid2D::Identity;
};

template <class TRoom> class LevelDescriptionGrid2D {
    using Graph = UndirectedAdjacencyListGraph<TRoom>;
    Graph graph_;
    std::vector<RoomDescriptionGrid2D> rooms_;

public:
    std::string Name;
    int MinimumRoomDistance = 0;
    std::vector<std::vector<TRoom>> Clusters;
    std::vector<FixedConfigurationConstraint<TRoom>> Constraints;
    std::optional<RoomTemplateRepeatMode> RoomTemplateRepeatModeDefault = RoomTemplateRepeatMode::NoRepeat;
    std::optional<RoomTemplateRepeatMode> RoomTemplateRepeatModeOverride;

    void AddRoom(const TRoom& room, RoomDescriptionGrid2D description) {
        if (description.RoomTemplates.empty())
            throw std::invalid_argument("Room has no templates");
        graph_.AddVertex(room);
        rooms_.push_back(std::move(description));
    }
    void AddConnection(const TRoom& a, const TRoom& b) {
        if (a == b)
            throw std::invalid_argument("Self connection");
        graph_.AddEdge(a, b);
    }
    const RoomDescriptionGrid2D& GetRoomDescription(const TRoom& room) const {
        return rooms_.at(graph_.Index(room));
    }
    Graph GetGraph(bool withoutCorridors = false, bool directed = false) const {
        Graph result(directed);
        auto hallway = [&](const TRoom& r) { return GetRoomDescription(r).IsCorridor; };
        for (const auto& r : graph_.Vertices) {
            if (hallway(r)) {
                const auto& ends = graph_.GetNeighbors(r);
                if (ends.size() != 2 || hallway(ends[0]) || hallway(ends[1]))
                    throw std::invalid_argument("A corridor needs exactly two non-corridor neighbors");
                if (withoutCorridors)
                    continue;
            }
            result.AddVertex(r);
        }
        if (withoutCorridors) {
            for (const auto& r : graph_.Vertices) {
                if (!hallway(r))
                    continue;
                auto ends = graph_.GetNeighbors(r);
                if (directed) {
                    auto isEdge = [&](const TRoom& a, const TRoom& b) {
                        return detail::Contains(graph_.Edges, Edge<TRoom>(a, b));
                    };
                    if (isEdge(ends[1], r))
                        std::swap(ends[0], ends[1]);
                    if (!isEdge(ends[0], r) || !isEdge(r, ends[1]))
                        throw std::invalid_argument("Expected room -> corridor -> room");
                }
                result.AddEdge(ends[0], ends[1]);
            }
        }
        for (const auto& e : graph_.Edges)
            if (!withoutCorridors || (!hallway(e.From) && !hallway(e.To)))
                result.AddEdge(e.From, e.To);
        return result;
    }
    Graph GetGraphWithoutCorridors() const { return GetGraph(true, false); }
};

template <class TRoom> struct LayoutDoorGrid2D {
    TRoom FromRoom, ToRoom;
    OrthogonalLineGrid2D DoorLine;
    DoorSocketPtr Socket;
    DoorType Type = DoorType::Undirected;
};

template <class TRoom> struct LayoutRoomGrid2D {
    TRoom Room;
    PolygonGrid2D Outline;
    Vector2Int Position;
    bool IsCorridor;
    RoomTemplateGrid2D RoomTemplate;
    RoomDescriptionGrid2D RoomDescription;
    TransformationGrid2D Transformation;
    std::vector<LayoutDoorGrid2D<TRoom>> Doors;
};

template <class TRoom> struct LayoutGrid2D {
    std::vector<LayoutRoomGrid2D<TRoom>> Rooms;
    explicit operator bool() const { return !Rooms.empty(); }
    const LayoutRoomGrid2D<TRoom>& GetRoom(const TRoom& room) const& {
        for (const auto& r : Rooms)
            if (r.Room == room)
                return r;
        throw std::out_of_range("Room is not in layout");
    }
    LayoutRoomGrid2D<TRoom> GetRoom(const TRoom& room) && {
        return static_cast<const LayoutGrid2D&>(*this).GetRoom(room);
    }
};

namespace GraphBasedGenerator::Grid2D {
using Edgar::FixedConfigurationConstraint;
using Edgar::LayoutDoorGrid2D;
using Edgar::LayoutGrid2D;
using Edgar::LayoutRoomGrid2D;
using Edgar::LevelDescriptionGrid2D;
} // namespace GraphBasedGenerator::Grid2D
} // namespace Edgar
