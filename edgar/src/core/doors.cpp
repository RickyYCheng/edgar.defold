// SPDX-License-Identifier: MIT
#include <edgar/doors.h>

namespace Edgar {
using V = Vector2Int;
using Line = OrthogonalLineGrid2D;
using D = Line::Direction;
using T = TransformationGrid2D;

bool DefaultDoorSocketResolver::AreCompatible(const DoorSocketPtr& a, const DoorSocketPtr& b) const {
    if (!a)
        return !b || b->IsCompatibleWith(nullptr);
    if (!b)
        return a->IsCompatibleWith(nullptr);
    const bool result = a->IsCompatibleWith(b.get());
    if (result != b->IsCompatibleWith(a.get()))
        throw std::logic_error("Door socket compatibility must be symmetric");
    return result;
}

DoorLineGrid2D::DoorLineGrid2D(OrthogonalLineGrid2D line, int length, DoorSocketPtr socket, DoorType type)
    : Line(line), Length(length), DoorSocket(std::move(socket)), Type(type) {
    if (length < 0)
        throw DoorModeException("Door length must be nonnegative");
}
bool DoorLineGrid2D::operator==(const DoorLineGrid2D& b) const {
    return Line == b.Line && Line.GetDirection() == b.Line.GetDirection() && Length == b.Length &&
           DoorSocket == b.DoorSocket && Type == b.Type;
}
SimpleDoorModeGrid2D::SimpleDoorModeGrid2D(int length, int margin, DoorSocketPtr socket)
    : DoorLength(length), CornerDistance(margin), DoorSocket(std::move(socket)) {
    if (length < 0 || margin < 0)
        throw DoorModeException("Door length and corner distance must be nonnegative");
}
DoorLinesGrid2D SimpleDoorModeGrid2D::GetDoors(const PolygonGrid2D& shape) const {
    DoorLinesGrid2D result;
    for (const auto& side : shape.GetLines()) {
        if (side.Length >= 2LL * CornerDistance + DoorLength)
            result.emplace_back(side.Shrink(CornerDistance, CornerDistance + DoorLength), DoorLength,
                                DoorSocket);
    }
    return result;
}

DoorLinesGrid2D ManualDoorModeGrid2D::GetDoors(const PolygonGrid2D& shape) const {
    DoorLinesGrid2D result;
    auto sides = shape.GetLines();
    for (size_t i = 0; i < Doors.size(); ++i) {
        const auto& door = Doors[i];
        Line opening(door.From, door.To);
        for (size_t j = 0; j < i; ++j) {
            const auto& other = Doors[j];
            if (other.Socket == door.Socket && other.Type == door.Type &&
                opening.GetNormalized() == Line(other.From, other.To).GetNormalized())
                throw DuplicateDoorPositionException("Duplicate manual door");
        }
        const size_t before = result.size();
        for (const auto& side : sides) {
            int from = side.Contains(door.From), to = side.Contains(door.To);
            if (from < 0 || to < 0)
                continue;
            V start = from <= to ? door.From : door.To;
            result.emplace_back(Line(start, start, side.GetDirection()), opening.Length, door.Socket,
                                door.Type);
        }
        if (result.size() == before)
            throw DoorLineOutsideOfOutlineException("Door " + opening.ToStringShort() +
                                                    " is not on the outline");
    }
    for (size_t i = 0; i < DoorLines.size(); ++i) {
        const auto& door = DoorLines[i];
        const auto& line = door.Line;
        for (size_t j = 0; j < i; ++j) {
            const auto& other = DoorLines[j];
            Line intersection;
            if (door.Length == other.Length && door.DoorSocket == other.DoorSocket &&
                OrthogonalLineIntersection::TryGetIntersection(other.Line, line, intersection))
                throw DuplicateDoorPositionException("Overlapping manual door positions");
        }
        const size_t before = result.size();
        for (const auto& side : sides) {
            if (side.Contains(line.From) < 0 || side.Contains(line.To) < 0)
                continue;
            D facing = line.GetDirection();
            if (facing == D::Undefined && door.Length)
                throw UndirectedDoorLine("A single start point with nonzero door length needs a direction");
            if (facing != D::Undefined && facing != side.GetDirection() &&
                facing != Line::GetOppositeDirection(side.GetDirection()))
                continue;
            V delta = side.GetDirectionVector();
            bool forward = facing == D::Undefined || facing == side.GetDirection();
            V farEnd = line.To + delta * (forward ? door.Length : -door.Length);
            if (side.Contains(farEnd) < 0)
                continue;
            V start = forward ? line.From : farEnd;
            result.emplace_back(Line(start, start + delta * line.Length, side.GetDirection()), door.Length,
                                door.DoorSocket, door.Type);
        }
        if (result.size() == before)
            throw DoorLineOutsideOfOutlineException("Door range " + line.ToStringShort() +
                                                    " is not on the outline");
    }
    return result;
}

D DoorUtils::TransformDirection(D d, T t) {
    auto unit = Line({}, {}, d).GetDirectionVector().Transform(t);
    return Line::GetDirection({}, unit);
}
DoorLineGrid2D DoorUtils::TransformDoorLine(const DoorLineGrid2D& door, T t) {
    const auto& line = door.Line;
    D d = TransformDirection(line.GetDirection(), t);
    Line transformed(line.From.Transform(t), line.To.Transform(t), d);
    // Reflection reverses boundary winding. Swap the full door endpoints,
    // including its width, so the new start positions still run clockwise.
    if (t >= T::MirrorX) {
        V offset = transformed.GetDirectionVector() * door.Length;
        transformed = transformed.SwitchOrientation() + offset;
    }
    return {transformed, door.Length, door.DoorSocket, door.Type};
}
DoorLinesGrid2D DoorUtils::MergeDoorLines(const DoorLinesGrid2D& lines) {
    DoorLinesGrid2D result;
    for (auto door : lines) {
        if (door.Line.GetDirection() == D::Undefined)
            throw UndirectedDoorLine("Door range has no direction");
        const V step = door.Line.GetDirectionVector();
        for (size_t i = 0; i < result.size();) {
            const auto& other = result[i];
            if (other.Type != door.Type || other.Length != door.Length ||
                other.DoorSocket != door.DoorSocket ||
                other.Line.GetDirection() != door.Line.GetDirection()) {
                ++i;
                continue;
            }
            if (door.Line.To + step == other.Line.From)
                door.Line = Line(door.Line.From, other.Line.To);
            else if (other.Line.To + step == door.Line.From)
                door.Line = Line(other.Line.From, door.Line.To);
            else {
                ++i;
                continue;
            }
            result.erase(result.begin() + i);
            i = 0;
        }
        result.push_back(std::move(door));
    }
    return result;
}

RoomTemplateGrid2D::RoomTemplateGrid2D(PolygonGrid2D outline, std::shared_ptr<const IDoorModeGrid2D> doors,
                                       std::string name, std::optional<RoomTemplateRepeatMode> repeat,
                                       std::vector<T> transformations)
    : Outline(std::move(outline)), Doors(std::move(doors)), Name(std::move(name)), RepeatMode(repeat),
      AllowedTransformations(std::move(transformations)) {
    if (!Doors)
        throw std::invalid_argument("Missing door mode");
    if (AllowedTransformations.empty())
        throw std::invalid_argument("At least one transformation is required");
}
} // namespace Edgar
