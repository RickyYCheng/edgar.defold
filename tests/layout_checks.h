// SPDX-License-Identifier: MIT
#pragma once
#include "test.h"
#include <edgar/edgar.h>

// Check the public output in authored room-local coordinates. No use of the
// generator's placement cache, normalization offsets or internal energy data.
template <class T>
void VerifyLayout(const Edgar::LevelDescriptionGrid2D<T>& level, const Edgar::LayoutGrid2D<T>& layout) {
    using namespace Edgar;
    const auto graph = level.GetGraph();
    const auto directed = level.GetGraph(false, true);
    CHECK(layout.Rooms.size() == graph.Vertices.size());
    for (const auto& v : graph.Vertices) {
        const auto& r = layout.GetRoom(v);
        const auto& desc = level.GetRoomDescription(v);
        CHECK(r.IsCorridor == desc.IsCorridor);
        CHECK(std::find(desc.RoomTemplates.begin(), desc.RoomTemplates.end(), r.RoomTemplate) !=
              desc.RoomTemplates.end());
        CHECK(r.Outline == r.RoomTemplate.Outline.Transform(r.Transformation));
        auto allowed = r.RoomTemplate.AllowedTransformations;
        CHECK(std::find(allowed.begin(), allowed.end(), r.Transformation) != allowed.end());
        auto neighbors = graph.GetNeighbors(v);
        CHECK(neighbors.size() == r.Doors.size());
        for (const auto& d : r.Doors) {
            CHECK(d.FromRoom == v);
            auto it = std::find(neighbors.begin(), neighbors.end(), d.ToRoom);
            CHECK(it != neighbors.end());
            neighbors.erase(it);
            CHECK(d.Type == DoorType::Undirected ||
                  (directed.HasEdge(v, d.ToRoom) ? d.Type == DoorType::Exit : d.Type == DoorType::Entrance));
            auto opening = d.DoorLine;
            bool onBoundary = false;
            for (const auto& l : r.Outline.GetLines()) {
                if (l.GetDirection() == opening.GetDirection() && l.Contains(opening.From) >= 0 &&
                    l.Contains(opening.To) >= 0)
                    onBoundary = true;
            }
            CHECK(onBoundary);
            bool allowedDoor = false;
            for (const auto& authored : r.RoomTemplate.Doors->GetDoors(r.RoomTemplate.Outline)) {
                auto range = DoorUtils::TransformDoorLine(authored, r.Transformation);
                if (range.Line.GetDirection() == opening.GetDirection() &&
                    range.Line.Contains(opening.From) >= 0 && range.Length == opening.Length &&
                    range.DoorSocket == d.Socket && range.Type == d.Type)
                    allowedDoor = true;
            }
            CHECK(allowedDoor);
            const auto& other = layout.GetRoom(d.ToRoom);
            bool paired = false;
            for (const auto& back : other.Doors) {
                if (!(back.ToRoom == v))
                    continue;
                CHECK((back.DoorLine + other.Position).SwitchOrientation() == opening + r.Position);
                CHECK(back.DoorLine.GetDirection() ==
                      OrthogonalLineGrid2D::GetOppositeDirection(opening.GetDirection()));
                CHECK(DefaultDoorSocketResolver().AreCompatible(d.Socket, back.Socket));
                paired = true;
            }
            CHECK(paired);
        }
        for (const auto& other : layout.Rooms) {
            if (other.Room == v)
                continue;
            int clearance = other.IsCorridor || r.IsCorridor || graph.HasEdge(v, other.Room)
                                ? 0
                                : level.MinimumRoomDistance;
            CHECK(PolygonOverlap::DoHaveMinimumDistance(r.Outline, r.Position, other.Outline, other.Position,
                                                        clearance));
        }
    }
    for (const auto& fixed : level.Constraints) {
        const auto& r = layout.GetRoom(fixed.Room);
        CHECK(r.RoomTemplate == *fixed.RoomTemplate);
        CHECK(r.Transformation == fixed.Transformation);
        if (fixed.Position)
            CHECK(r.Position == *fixed.Position);
    }
}
