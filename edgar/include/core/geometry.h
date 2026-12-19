// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace Edgar {

enum class TransformationGrid2D {
    Identity,
    Rotate90,
    Rotate180,
    Rotate270,
    MirrorX,
    MirrorY,
    Diagonal13,
    Diagonal24
};

struct TransformationGrid2DHelper {
    static std::vector<TransformationGrid2D> GetAll();
    static std::vector<TransformationGrid2D> GetRotations(bool includeIdentity = true);
    static std::vector<TransformationGrid2D> GetAllTransformationsOld() { return GetAll(); }
};

namespace detail {
inline int Coordinate(int64_t x) {
    if (x < INT32_MIN || x > INT32_MAX)
        throw std::overflow_error("Grid coordinate overflow");
    return static_cast<int>(x);
}
} // namespace detail

struct Vector2Int {
    int X = 0;
    int Y = 0;

    constexpr Vector2Int() = default;
    constexpr Vector2Int(int x, int y) : X(x), Y(y) {}
    static int ManhattanDistance(Vector2Int a, Vector2Int b);
    static double EuclideanDistance(Vector2Int a, Vector2Int b);
    static int MaxDistance(Vector2Int a, Vector2Int b);
    Vector2Int RotateAroundCenter(int degrees) const;
    Vector2Int Transform(TransformationGrid2D transformation) const;
    int DotProduct(Vector2Int other) const;
    Vector2Int ElementWiseProduct(Vector2Int other) const;
    std::vector<Vector2Int> GetAdjacentVectors() const;
    std::vector<Vector2Int> GetAdjacentAndDiagonalVectors() const;
    Vector2Int operator+(Vector2Int b) const {
        return {detail::Coordinate(int64_t(X) + b.X), detail::Coordinate(int64_t(Y) + b.Y)};
    }
    Vector2Int operator-(Vector2Int b) const {
        return {detail::Coordinate(int64_t(X) - b.X), detail::Coordinate(int64_t(Y) - b.Y)};
    }
    Vector2Int operator-() const { return Vector2Int{} - *this; }
    Vector2Int operator*(int n) const {
        return {detail::Coordinate(int64_t(X) * n), detail::Coordinate(int64_t(Y) * n)};
    }
    friend Vector2Int operator*(int n, Vector2Int b) { return b * n; }
    bool operator==(Vector2Int b) const { return X == b.X && Y == b.Y; }
    bool operator!=(Vector2Int b) const { return !(*this == b); }
    bool operator<(Vector2Int b) const { return X < b.X || (X == b.X && Y < b.Y); }
    bool operator>(Vector2Int b) const { return b < *this; }
    bool operator<=(Vector2Int b) const { return !(b < *this); }
    bool operator>=(Vector2Int b) const { return !(*this < b); }
    int CompareTo(Vector2Int b) const { return *this < b ? -1 : (*this == b ? 0 : 1); }
    bool Equals(Vector2Int b) const { return *this == b; }
    std::string ToStringShort() const;
    std::string ToString() const;
};

// Endpoints are inclusive. A single point can still have a direction (e.g. a fixed door).
struct OrthogonalLineGrid2D {
    enum class Direction { Undefined, Top, Right, Bottom, Left };
    Vector2Int From, To;
    int Length = 0;
    OrthogonalLineGrid2D() = default;
    OrthogonalLineGrid2D(Vector2Int from, Vector2Int to, Direction direction = Direction::Undefined);
    Direction GetDirection() const { return direction_; }
    static Direction GetDirection(Vector2Int from, Vector2Int to);
    static Direction GetOppositeDirection(Direction direction);
    static Direction RotateDirection(Direction direction, int degrees);
    Vector2Int GetDirectionVector() const;
    int ComputeRotation() const;
    OrthogonalLineGrid2D Rotate(int degrees, bool checkDirection = true) const;
    OrthogonalLineGrid2D SwitchOrientation() const;
    OrthogonalLineGrid2D Shrink(int from, int to) const;
    OrthogonalLineGrid2D Shrink(int length) const { return Shrink(length, length); }
    OrthogonalLineGrid2D GetNormalized() const;
    int Contains(Vector2Int point) const;
    Vector2Int GetNthPoint(int n) const;
    std::vector<Vector2Int> GetPoints() const;
    OrthogonalLineGrid2D operator+(Vector2Int p) const { return {From + p, To + p, direction_}; }
    friend OrthogonalLineGrid2D operator+(Vector2Int p, OrthogonalLineGrid2D l) { return l + p; }
    bool operator==(const OrthogonalLineGrid2D& b) const { return From == b.From && To == b.To; }
    bool operator!=(const OrthogonalLineGrid2D& b) const { return !(*this == b); }
    bool Equals(const OrthogonalLineGrid2D& b) const { return *this == b; }
    std::string ToStringShort() const;
    std::string ToString() const;

private:
    Direction direction_ = Direction::Undefined;
};

class OrthogonalLineIntersection {
    using Line = OrthogonalLineGrid2D;
    using Lines = std::vector<Line>;

public:
    static bool TryGetIntersection(const Line& a, const Line& b, Line& intersection);
    static Lines GetIntersections(const Lines& a, const Lines& b, Vector2Int offset = {});
    static bool DoIntersect(const Lines& a, const Lines& b);
    static bool DoIntersect(const Lines& a, const Line& b);
    static Lines PartitionByIntersection(const Line& line, const Lines& intersection);
    static Lines RemoveIntersections(const Lines& lines);
};

struct RectangleGrid2D {
    Vector2Int A, B, Center;
    int Width, Height;
    int64_t Area;
    RectangleGrid2D(Vector2Int a, Vector2Int b);
    RectangleGrid2D Rotate(int degrees) const;
    RectangleGrid2D operator+(Vector2Int p) const { return {A + p, B + p}; }
    bool operator==(const RectangleGrid2D& b) const { return A == b.A && B == b.B; }
    bool operator!=(const RectangleGrid2D& b) const { return !(*this == b); }
};

class PolygonGrid2D {
    std::vector<Vector2Int> points_;

public:
    static constexpr std::array<int, 4> PossibleRotations{0, 90, 180, 270};
    RectangleGrid2D BoundingRectangle;
    explicit PolygonGrid2D(std::vector<Vector2Int> points);
    static PolygonGrid2D GetSquare(int a) { return GetRectangle(a, a); }
    static PolygonGrid2D GetRectangle(int width, int height);
    const std::vector<Vector2Int>& GetPoints() const& { return points_; }
    std::vector<Vector2Int> GetPoints() && { return std::move(points_); }
    std::vector<OrthogonalLineGrid2D> GetLines() const;
    PolygonGrid2D Scale(Vector2Int factor) const;
    PolygonGrid2D Rotate(int degrees) const;
    PolygonGrid2D Transform(TransformationGrid2D transformation) const;
    std::vector<PolygonGrid2D> GetAllRotations() const;
    std::vector<PolygonGrid2D> GetAllTransformations() const;
    PolygonGrid2D operator+(Vector2Int position) const;
    bool operator==(const PolygonGrid2D& b) const { return points_ == b.points_; }
    bool operator!=(const PolygonGrid2D& b) const { return !(*this == b); }
    bool Equals(const PolygonGrid2D& b) const { return *this == b; }
    std::string ToString() const;
};

class PolygonGrid2DBuilder {
    std::vector<Vector2Int> points_;

public:
    PolygonGrid2DBuilder& AddPoint(int x, int y) {
        points_.emplace_back(x, y);
        return *this;
    }
    PolygonGrid2D Build() const { return PolygonGrid2D(points_); }
};

struct GridPolygonUtils {
    static PolygonGrid2D NormalizePolygon(const PolygonGrid2D& polygon);
};

class GridPolygonPartitioning {
    using Pairs = std::vector<std::pair<int, int>>;

public:
    static std::vector<RectangleGrid2D> GetPartitions(const PolygonGrid2D& polygon);
    static std::pair<std::vector<int>, std::vector<int>> BipartiteVertexCover(int left, int right,
                                                                              const Pairs& edges);
    static std::vector<int> BipartiteIndependentSet(int left, int right, const Pairs& edges);
};

class PolygonOverlap {
    using Polygon = PolygonGrid2D;
    using Rect = RectangleGrid2D;
    using V = Vector2Int;

public:
    static bool DoOverlap(const Rect& a, const Rect& b);
    static bool DoOverlap(const Rect& a, V pa, const Rect& b, V pb);
    static bool DoOverlap(const Polygon& a, V pa, const Polygon& b, V pb);
    static int64_t OverlapArea(const Polygon& a, V pa, const Polygon& b, V pb);
    static bool DoTouch(const Polygon& a, V pa, const Polygon& b, V pb, int minimumLength = 0);
    static bool DoHaveMinimumDistance(const Polygon& a, V pa, const Polygon& b, V pb, int minimumDistance);
    static int GetDistance(const Polygon& a, V pa, const Polygon& b, V pb);
    static std::vector<std::pair<V, bool>> OverlapAlongLine(const Polygon& moving, const Polygon& fixed,
                                                            const OrthogonalLineGrid2D& line);
};

namespace Geometry {
using Edgar::OrthogonalLineGrid2D;
using Edgar::PolygonGrid2D;
using Edgar::PolygonGrid2DBuilder;
using Edgar::RectangleGrid2D;
using Edgar::TransformationGrid2D;
using Edgar::TransformationGrid2DHelper;
using Edgar::Vector2Int;
} // namespace Geometry
} // namespace Edgar
