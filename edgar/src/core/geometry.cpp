// SPDX-License-Identifier: MIT
#include <edgar/geometry.h>

#include <cmath>
#include <limits>

namespace Edgar {
using V = Vector2Int;
using Line = OrthogonalLineGrid2D;
using D = Line::Direction;
using T = TransformationGrid2D;
using detail::Coordinate;

namespace {
int QuarterTurns(int degrees) {
    if (degrees % 90)
        throw std::invalid_argument("Degrees must be a multiple of 90");
    return (degrees / 90 % 4 + 4) % 4;
}

int Negate(int n) {
    return Coordinate(-int64_t(n));
}

RectangleGrid2D CheckOutline(const std::vector<V>& p) {
    const size_t n = p.size();
    if (n < 4)
        throw std::invalid_argument("A polygon needs at least four vertices");
    V low = p[0], high = p[0];
    std::vector<Line> sides;
    sides.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        V a = p[i], b = p[(i + 1) % n], c = p[(i + 2) % n];
        if (a == b || (a.X == b.X) == (b.X == c.X))
            throw std::invalid_argument("Polygon sides must be nonempty and alternate axes");
        sides.emplace_back(a, b);
        low.X = std::min(low.X, a.X);
        low.Y = std::min(low.Y, a.Y);
        high.X = std::max(high.X, a.X);
        high.Y = std::max(high.Y, a.Y);
    }
    // At the lowest leftmost vertex a clockwise simple contour must go up.
    size_t left = size_t(std::min_element(p.begin(), p.end()) - p.begin());
    if (sides[left].GetDirection() != D::Top)
        throw std::invalid_argument("Polygon vertices must be clockwise");
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 2; j < n; ++j) {
            if (i == 0 && j == n - 1)
                continue;
            Line intersection;
            if (OrthogonalLineIntersection::TryGetIntersection(sides[i], sides[j], intersection))
                throw std::invalid_argument("Polygon sides must not intersect");
        }
    }
    return {low, high};
}
} // namespace

std::vector<T> TransformationGrid2DHelper::GetAll() {
    return {T::Identity, T::Rotate90, T::Rotate180,  T::Rotate270,
            T::MirrorX,  T::MirrorY,  T::Diagonal13, T::Diagonal24};
}
std::vector<T> TransformationGrid2DHelper::GetRotations(bool includeIdentity) {
    auto all = GetAll();
    return {all.begin() + (includeIdentity ? 0 : 1), all.begin() + 4};
}

int V::ManhattanDistance(V a, V b) {
    return Coordinate(std::abs(int64_t(a.X) - b.X) + std::abs(int64_t(a.Y) - b.Y));
}
double V::EuclideanDistance(V a, V b) {
    return std::hypot(double(a.X) - b.X, double(a.Y) - b.Y);
}
int V::MaxDistance(V a, V b) {
    return Coordinate(std::max(std::abs(int64_t(a.X) - b.X), std::abs(int64_t(a.Y) - b.Y)));
}
V V::RotateAroundCenter(int degrees) const {
    return Transform(static_cast<T>(QuarterTurns(degrees)));
}
V V::Transform(T transformation) const {
    switch (transformation) {
        case T::Identity:
            return *this;
        case T::Rotate90:
            return {Y, Negate(X)};
        case T::Rotate180:
            return -*this;
        case T::Rotate270:
            return {Negate(Y), X};
        case T::MirrorX:
            return {X, Negate(Y)};
        case T::MirrorY:
            return {Negate(X), Y};
        case T::Diagonal13:
            return {Y, X};
        case T::Diagonal24:
            return {Negate(Y), Negate(X)};
    }
    throw std::invalid_argument("Unknown transformation");
}
int V::DotProduct(V b) const {
    const int64_t x = int64_t(X) * b.X, y = int64_t(Y) * b.Y;
    if (y > 0 && x > INT64_MAX - y)
        throw std::overflow_error("Dot product overflow");
    return Coordinate(x + y);
}
V V::ElementWiseProduct(V b) const {
    return {Coordinate(int64_t(X) * b.X), Coordinate(int64_t(Y) * b.Y)};
}
std::vector<V> V::GetAdjacentVectors() const {
    return {*this + V(1, 0), *this - V(1, 0), *this + V(0, 1), *this - V(0, 1)};
}
std::vector<V> V::GetAdjacentAndDiagonalVectors() const {
    auto v = GetAdjacentVectors();
    v.insert(v.end(), {*this + V(1, 1), *this - V(1, 1), *this + V(-1, 1), *this + V(1, -1)});
    return v;
}
std::string V::ToStringShort() const {
    return "[" + std::to_string(X) + ", " + std::to_string(Y) + "]";
}
std::string V::ToString() const {
    return "IntVector2(" + std::to_string(X) + ", " + std::to_string(Y) + ")";
}

Line::OrthogonalLineGrid2D(V a, V b, D direction)
    : From(a), To(b), Length(V::ManhattanDistance(a, b)), direction_(GetDirection(a, b)) {
    if (direction < D::Undefined || direction > D::Left)
        throw std::invalid_argument("Invalid line direction");
    if (Length == 0)
        direction_ = direction;
    else if (direction != D::Undefined && direction != direction_)
        throw std::invalid_argument("Line direction disagrees with endpoints");
}
D Line::GetDirection(V a, V b) {
    if (a == b)
        return D::Undefined;
    if (a.X == b.X)
        return a.Y < b.Y ? D::Top : D::Bottom;
    if (a.Y == b.Y)
        return a.X < b.X ? D::Right : D::Left;
    throw std::invalid_argument("Line must be axis aligned");
}
D Line::GetOppositeDirection(D d) {
    return d == D::Undefined ? d : RotateDirection(d, 180);
}
D Line::RotateDirection(D d, int degrees) {
    if (d < D::Top || d > D::Left)
        throw std::invalid_argument("Cannot rotate an undefined direction");
    return static_cast<D>((int(d) - 1 + QuarterTurns(degrees)) % 4 + 1);
}
V Line::GetDirectionVector() const {
    switch (direction_) {
        case D::Top:
            return {0, 1};
        case D::Right:
            return {1, 0};
        case D::Bottom:
            return {0, -1};
        case D::Left:
            return {-1, 0};
        default:
            throw std::logic_error("Point has no direction");
    }
}
int Line::ComputeRotation() const {
    if (direction_ == D::Undefined)
        throw std::logic_error("Point has no direction");
    return 90 * ((6 - int(direction_)) % 4);
}
Line Line::Rotate(int degrees, bool checkDirection) const {
    return {From.RotateAroundCenter(degrees), To.RotateAroundCenter(degrees),
            checkDirection ? RotateDirection(direction_, degrees) : D::Undefined};
}
Line Line::SwitchOrientation() const {
    return {To, From, GetOppositeDirection(direction_)};
}
Line Line::Shrink(int from, int to) const {
    if (int64_t(from) + to > Length)
        throw std::invalid_argument("Shrink would remove every point");
    auto d = GetDirectionVector();
    return {From + d * from, To - d * to, direction_};
}
Line Line::GetNormalized() const {
    return From <= To ? *this : SwitchOrientation();
}
int Line::Contains(V point) const {
    if (point.X < std::min(From.X, To.X) || point.X > std::max(From.X, To.X) ||
        point.Y < std::min(From.Y, To.Y) || point.Y > std::max(From.Y, To.Y))
        return -1;
    return V::ManhattanDistance(From, point);
}
V Line::GetNthPoint(int n) const {
    if (n < 0 || n > Length)
        throw std::out_of_range("Point index outside line");
    return n == 0 ? From : From + GetDirectionVector() * n;
}
std::vector<V> Line::GetPoints() const {
    std::vector<V> result;
    result.reserve(size_t(Length) + 1);
    for (int i = 0; i < Length; ++i)
        result.push_back(GetNthPoint(i));
    result.push_back(To);
    return result;
}
std::string Line::ToStringShort() const {
    return From.ToStringShort() + " -> " + To.ToStringShort();
}
std::string Line::ToString() const {
    static const char* names[] = {"Undefined", "Top", "Right", "Bottom", "Left"};
    return "IntLine: " + ToStringShort() + " (" + names[int(direction_)] + ")";
}

bool OrthogonalLineIntersection::TryGetIntersection(const Line& a, const Line& b, Line& result) {
    const auto x = a.GetNormalized(), y = b.GetNormalized();
    V low{std::max(x.From.X, y.From.X), std::max(x.From.Y, y.From.Y)};
    V high{std::min(x.To.X, y.To.X), std::min(x.To.Y, y.To.Y)};
    if (low.X > high.X || low.Y > high.Y) {
        result = Line{};
        return false;
    }
    result = Line(low, high);
    return true;
}
std::vector<Line> OrthogonalLineIntersection::GetIntersections(const Lines& a, const Lines& b, V offset) {
    Lines result;
    Line hit;
    for (const auto& x : a) {
        auto line = x + offset;
        for (const auto& y : b)
            if (TryGetIntersection(line, y, hit))
                result.push_back(hit);
    }
    return result;
}
bool OrthogonalLineIntersection::DoIntersect(const Lines& a, const Lines& b) {
    for (const auto& x : a)
        if (DoIntersect(b, x))
            return true;
    return false;
}
bool OrthogonalLineIntersection::DoIntersect(const Lines& a, const Line& b) {
    Line hit;
    for (const auto& x : a)
        if (TryGetIntersection(x, b, hit))
            return true;
    return false;
}
std::vector<Line> OrthogonalLineIntersection::PartitionByIntersection(const Line& l, const Lines& cuts) {
    std::vector<std::pair<int, int>> ranges;
    for (const auto& cut : cuts) {
        int a = l.Contains(cut.From), b = l.Contains(cut.To);
        if (a < 0 || b < 0)
            throw std::invalid_argument("Intersection is not contained in line");
        ranges.push_back(std::minmax(a, b));
    }
    std::sort(ranges.begin(), ranges.end());
    int64_t next = 0;
    Lines result;
    for (auto [start, end] : ranges) {
        if (start < next)
            throw std::invalid_argument("Intersections must not overlap");
        if (next < start)
            result.emplace_back(l.GetNthPoint(int(next)), l.GetNthPoint(start - 1), l.GetDirection());
        next = int64_t(end) + 1;
    }
    if (next <= l.Length)
        result.emplace_back(l.GetNthPoint(int(next)), l.To, l.GetDirection());
    return result;
}
std::vector<Line> OrthogonalLineIntersection::RemoveIntersections(const Lines& lines) {
    Lines result;
    for (const auto& l : lines) {
        auto hits = GetIntersections({l}, result);
        if (hits.empty())
            result.push_back(l);
        else {
            auto pieces = PartitionByIntersection(l, hits);
            result.insert(result.end(), pieces.begin(), pieces.end());
        }
    }
    return result;
}

RectangleGrid2D::RectangleGrid2D(V a, V b)
    : A(std::min(a.X, b.X), std::min(a.Y, b.Y)), B(std::max(a.X, b.X), std::max(a.Y, b.Y)),
      Center(int((int64_t(A.X) + B.X) / 2), int((int64_t(A.Y) + B.Y) / 2)),
      Width(Coordinate(int64_t(B.X) - A.X)), Height(Coordinate(int64_t(B.Y) - A.Y)),
      Area(int64_t(Width) * Height) {
    if (!Width || !Height)
        throw std::invalid_argument("Rectangle dimensions must be positive");
}
RectangleGrid2D RectangleGrid2D::Rotate(int degrees) const {
    return {A.RotateAroundCenter(degrees), B.RotateAroundCenter(degrees)};
}

PolygonGrid2D::PolygonGrid2D(std::vector<V> p)
    : points_(std::move(p)), BoundingRectangle(CheckOutline(points_)) {}
PolygonGrid2D PolygonGrid2D::GetRectangle(int width, int height) {
    if (width <= 0 || height <= 0)
        throw std::invalid_argument("Rectangle dimensions must be positive");
    return PolygonGrid2D({{0, 0}, {0, height}, {width, height}, {width, 0}});
}
std::vector<Line> PolygonGrid2D::GetLines() const {
    std::vector<Line> sides;
    sides.reserve(points_.size());
    V prev = points_.back();
    for (auto p : points_) {
        sides.emplace_back(prev, p);
        prev = p;
    }
    return sides;
}
PolygonGrid2D PolygonGrid2D::Scale(V f) const {
    if (f.X <= 0 || f.Y <= 0)
        throw std::invalid_argument("Scale must be positive");
    auto p = points_;
    for (auto& v : p)
        v = v.ElementWiseProduct(f);
    return PolygonGrid2D(std::move(p));
}
PolygonGrid2D PolygonGrid2D::Rotate(int degrees) const {
    return Transform(static_cast<T>(QuarterTurns(degrees)));
}
PolygonGrid2D PolygonGrid2D::Transform(T t) const {
    auto p = points_;
    for (auto& v : p)
        v = v.Transform(t);
    if (t >= T::MirrorX)
        std::reverse(p.begin() + 1, p.end());
    return PolygonGrid2D(std::move(p));
}
std::vector<PolygonGrid2D> PolygonGrid2D::GetAllRotations() const {
    std::vector<PolygonGrid2D> result;
    for (int r : PossibleRotations)
        result.push_back(Rotate(r));
    return result;
}
std::vector<PolygonGrid2D> PolygonGrid2D::GetAllTransformations() const {
    std::vector<PolygonGrid2D> result;
    for (auto t : TransformationGrid2DHelper::GetAll())
        result.push_back(Transform(t));
    return result;
}
PolygonGrid2D PolygonGrid2D::operator+(V offset) const {
    auto copy = *this;
    for (auto& v : copy.points_)
        v = v + offset;
    copy.BoundingRectangle = BoundingRectangle + offset;
    return copy;
}
std::string PolygonGrid2D::ToString() const {
    std::string s = "Polygon: (";
    for (auto p : points_) {
        if (s.back() != '(')
            s += ",";
        s += p.ToStringShort();
    }
    return s + ")";
}
PolygonGrid2D GridPolygonUtils::NormalizePolygon(const PolygonGrid2D& polygon) {
    auto p = polygon.GetPoints();
    std::rotate(p.begin(), std::min_element(p.begin(), p.end()), p.end());
    return PolygonGrid2D(std::move(p));
}
} // namespace Edgar
