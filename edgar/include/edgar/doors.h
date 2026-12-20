// SPDX-License-Identifier: MIT
#pragma once

#include <edgar/geometry.h>
#include <memory>
#include <optional>
#include <type_traits>

namespace Edgar {

enum class DoorType { Undirected, Entrance, Exit };
enum class RoomTemplateRepeatMode { AllowRepeat, NoImmediate, NoRepeat };

struct IDoorSocket {
    virtual ~IDoorSocket() = default;
    virtual bool IsCompatibleWith(const IDoorSocket* otherSocket) const = 0;
    virtual const std::string* GetName() const { return nullptr; }
};
using DoorSocketPtr = std::shared_ptr<const IDoorSocket>;

class NamedDoorSocket final : public IDoorSocket {
    std::string name_;

public:
    explicit NamedDoorSocket(std::string name) : name_(std::move(name)) {}
    const std::string* GetName() const override { return &name_; }
    bool IsCompatibleWith(const IDoorSocket* other) const override {
        return other && other->GetName() && name_ == *other->GetName();
    }
};

struct IDoorSocketResolver {
    virtual ~IDoorSocketResolver() = default;
    virtual bool AreCompatible(const DoorSocketPtr& a, const DoorSocketPtr& b) const = 0;
};
struct DefaultDoorSocketResolver final : IDoorSocketResolver {
    bool AreCompatible(const DoorSocketPtr& a, const DoorSocketPtr& b) const override;
};

struct DoorModeException : std::invalid_argument {
    using std::invalid_argument::invalid_argument;
};
struct DuplicateDoorPositionException : DoorModeException {
    using DoorModeException::DoorModeException;
};
struct DoorLineOutsideOfOutlineException : DoorModeException {
    using DoorModeException::DoorModeException;
};
struct UndirectedDoorLine : DoorModeException {
    using DoorModeException::DoorModeException;
};

struct DoorGrid2D {
    Vector2Int From, To;
    DoorSocketPtr Socket;
    DoorType Type;
    DoorGrid2D(Vector2Int from, Vector2Int to, DoorSocketPtr socket = {},
               DoorType type = DoorType::Undirected)
        : From(from), To(to), Socket(std::move(socket)), Type(type) {}
};

// Line contains the possible start points. Length is the width of a single door.
struct DoorLineGrid2D {
    OrthogonalLineGrid2D Line;
    int Length;
    DoorSocketPtr DoorSocket;
    DoorType Type;
    DoorLineGrid2D(OrthogonalLineGrid2D line, int length, DoorSocketPtr socket = {},
                   DoorType type = DoorType::Undirected);
    bool operator==(const DoorLineGrid2D& other) const;
    bool Equals(const DoorLineGrid2D& other) const { return *this == other; }
};
using DoorLinesGrid2D = std::vector<DoorLineGrid2D>;

struct IDoorModeGrid2D {
    virtual ~IDoorModeGrid2D() = default;
    virtual DoorLinesGrid2D GetDoors(const PolygonGrid2D& shape) const = 0;
};

struct SimpleDoorModeGrid2D : IDoorModeGrid2D {
    int DoorLength, CornerDistance;
    DoorSocketPtr DoorSocket;
    SimpleDoorModeGrid2D(int doorLength, int cornerDistance, DoorSocketPtr socket = {});
    DoorLinesGrid2D GetDoors(const PolygonGrid2D& shape) const override;
};

struct ManualDoorModeGrid2D : IDoorModeGrid2D {
    std::vector<DoorGrid2D> Doors;
    DoorLinesGrid2D DoorLines;
    ManualDoorModeGrid2D() = default;
    explicit ManualDoorModeGrid2D(std::vector<DoorGrid2D> doors) : Doors(std::move(doors)) {}
    explicit ManualDoorModeGrid2D(DoorLinesGrid2D lines) : DoorLines(std::move(lines)) {}
    DoorLinesGrid2D GetDoors(const PolygonGrid2D& shape) const override;
};

struct DoorUtils {
    static DoorLinesGrid2D MergeDoorLines(const DoorLinesGrid2D& lines);
    static DoorLineGrid2D TransformDoorLine(const DoorLineGrid2D& line, TransformationGrid2D t);
    static OrthogonalLineGrid2D::Direction TransformDirection(OrthogonalLineGrid2D::Direction d,
                                                              TransformationGrid2D t);
};

class RoomTemplateGrid2D {
    // Copies identify the same author-supplied template, even across room descriptions.
    // Separately constructed templates with identical geometry are still distinct.
    struct Identity {};
    std::shared_ptr<const Identity> id_ = std::make_shared<const Identity>();

public:
    PolygonGrid2D Outline;
    std::shared_ptr<const IDoorModeGrid2D> Doors;
    std::string Name;
    std::optional<RoomTemplateRepeatMode> RepeatMode;
    std::vector<TransformationGrid2D> AllowedTransformations;

    RoomTemplateGrid2D(PolygonGrid2D outline, std::shared_ptr<const IDoorModeGrid2D> doors,
                       std::string name = "Room template",
                       std::optional<RoomTemplateRepeatMode> repeatMode = {},
                       std::vector<TransformationGrid2D> allowedTransformations = {
                           TransformationGrid2D::Identity});

    template <class Mode, std::enable_if_t<std::is_base_of_v<IDoorModeGrid2D, Mode>, int> = 0>
    RoomTemplateGrid2D(
        PolygonGrid2D outline, Mode doors, std::string name = "Room template",
        std::optional<RoomTemplateRepeatMode> repeatMode = {},
        std::vector<TransformationGrid2D> allowedTransformations = {TransformationGrid2D::Identity})
        : RoomTemplateGrid2D(std::move(outline), std::make_shared<Mode>(std::move(doors)), std::move(name),
                             repeatMode, std::move(allowedTransformations)) {}
    bool operator==(const RoomTemplateGrid2D& b) const { return id_ == b.id_; }
    bool operator!=(const RoomTemplateGrid2D& b) const { return !(*this == b); }
};

struct RoomDescriptionGrid2D {
    bool IsCorridor;
    std::vector<RoomTemplateGrid2D> RoomTemplates;
    RoomDescriptionGrid2D(bool isCorridor, std::vector<RoomTemplateGrid2D> roomTemplates)
        : IsCorridor(isCorridor), RoomTemplates(std::move(roomTemplates)) {
        if (RoomTemplates.empty())
            throw std::invalid_argument("A room needs at least one template");
    }
};

namespace GraphBasedGenerator::Common {
using Edgar::RoomTemplateRepeatMode;
namespace Doors {
using Edgar::DefaultDoorSocketResolver;
using Edgar::DoorType;
using Edgar::IDoorSocket;
using Edgar::IDoorSocketResolver;
} // namespace Doors
} // namespace GraphBasedGenerator::Common
namespace GraphBasedGenerator::Grid2D {
using Edgar::DoorGrid2D;
using Edgar::DoorLineGrid2D;
using Edgar::IDoorModeGrid2D;
using Edgar::ManualDoorModeGrid2D;
using Edgar::RoomDescriptionGrid2D;
using Edgar::RoomTemplateGrid2D;
using Edgar::SimpleDoorModeGrid2D;
} // namespace GraphBasedGenerator::Grid2D
} // namespace Edgar
