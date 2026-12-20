// SPDX-License-Identifier: MIT
#include <edgar/configuration_spaces.h>
#include "overlap.h"

namespace Edgar {
using V = Vector2Int;
using Line = OrthogonalLineGrid2D;
using Lines = std::vector<Line>;
using Side = Line::Direction;
using Dir = ConfigurationSpaceDirection;
using Instance = RoomTemplateInstanceGrid2D;
using Space = ConfigurationSpaceGrid2D;
using Generator = ConfigurationSpacesGenerator;
using Intersection = OrthogonalLineIntersection;

bool Space::Contains(V position) const {
    return std::any_of(Lines.begin(), Lines.end(),
                       [&](const auto& line) { return line.Contains(position) >= 0; });
}
V Space::GetRandomPosition(Random& rng) const {
    uint64_t total = 0;
    for (const auto& line : Lines)
        total += uint64_t(line.Length) + 1;
    if (!total)
        throw std::logic_error("Configuration space is empty");
    uint64_t index = uint64_t(rng.NextDouble() * double(total));
    for (const auto& line : Lines) {
        if (index <= uint64_t(line.Length))
            return line.GetNthPoint(int(index));
        index -= uint64_t(line.Length) + 1;
    }
    return Lines.back().To;
}
std::vector<V> Space::ShuffleAndSamplePositions(int maxPoints, Random& rng) const {
    if (maxPoints < 1)
        throw std::invalid_argument("Expected a positive sample count");
    auto shuffled = Lines;
    rng.Shuffle(shuffled);
    std::vector<V> result;
    for (const auto& line : shuffled) {
        if (line.Length > maxPoints) {
            int step = line.Length / maxPoints;
            for (int i = 0; i < maxPoints; ++i)
                result.push_back(line.GetNthPoint(i == maxPoints - 1 ? line.Length : i * step));
        } else {
            auto points = line.GetPoints();
            rng.Shuffle(points);
            result.insert(result.end(), points.begin(), points.end());
        }
    }
    return result;
}

Generator::ConfigurationSpacesGenerator(std::shared_ptr<const IDoorSocketResolver> resolver)
    : resolver_(resolver ? std::move(resolver) : std::make_shared<DefaultDoorSocketResolver>()) {}

std::vector<Instance> Generator::GetRoomTemplateInstances(const RoomTemplateGrid2D& t) {
    std::vector<Instance> result;
    if (!t.Doors || t.AllowedTransformations.empty())
        throw std::invalid_argument("Invalid room template");
    const auto doors = t.Doors->GetDoors(t.Outline);
    for (auto transform : t.AllowedTransformations) {
        auto shape = t.Outline.Transform(transform);
        auto translation = -shape.BoundingRectangle.A;
        auto normalized = GridPolygonUtils::NormalizePolygon(shape + translation);
        DoorLinesGrid2D rotated;
        for (const auto& door : doors) {
            auto transformed = DoorUtils::TransformDoorLine(door, transform);
            transformed.Line = transformed.Line + translation;
            rotated.push_back(std::move(transformed));
        }
        auto equivalent = std::find_if(result.begin(), result.end(), [&](const Instance& other) {
            return other.RoomShape == normalized &&
                   std::is_permutation(rotated.begin(), rotated.end(), other.DoorLines.begin(),
                                       other.DoorLines.end());
        });
        if (equivalent == result.end())
            result.push_back({t, std::move(normalized), std::move(rotated), {transform}});
        else if (std::find(equivalent->Transformations.begin(), equivalent->Transformations.end(),
                           transform) == equivalent->Transformations.end())
            equivalent->Transformations.push_back(transform);
    }
    return result;
}

namespace {
bool Allows(DoorType type, Dir direction, bool moving) {
    if (direction == Dir::Undirected || type == DoorType::Undirected)
        return true;
    const bool incoming = (direction == Dir::FromFixedToMoving) == moving;
    return type == (incoming ? DoorType::Entrance : DoorType::Exit);
}
void AddValid(Lines& output, const Line& line, const detail::Rectangles& moving,
              const detail::Rectangles& fixed) {
    auto blocked = detail::Blocked(moving, fixed, line);
    if (blocked.empty())
        output.push_back(line);
    else {
        auto parts = detail::Subtract(line, blocked);
        output.insert(output.end(), parts.begin(), parts.end());
    }
}
} // namespace

Space Generator::GetConfigurationSpace(const Poly& m, const Mode& md, const Poly& f, const Mode& fd,
                                       Offsets offsets) const {
    return GetConfigurationSpace(m, md, f, fd, Dir::Undirected, std::move(offsets));
}
Space Generator::GetConfigurationSpace(const Poly& m, const Mode& md, const Poly& f, const Mode& fd,
                                       Dir direction, Offsets offsets) const {
    return GetConfigurationSpace(m, md.GetDoors(m), f, fd.GetDoors(f), direction, std::move(offsets));
}
Space Generator::GetConfigurationSpace(const Instance& m, const Instance& f, Dir direction,
                                       Offsets offsets) const {
    return GetConfigurationSpace(m.RoomShape, m.DoorLines, f.RoomShape, f.DoorLines, direction,
                                 std::move(offsets));
}
Space Generator::GetConfigurationSpace(const Instance& m, const Instance& f, Offsets offsets) const {
    return GetConfigurationSpace(m, f, Dir::Undirected, std::move(offsets));
}

Space Generator::GetConfigurationSpace(const Poly& m, const DoorLinesGrid2D& md, const Poly& f,
                                       const DoorLinesGrid2D& fd, Dir direction, Offsets offsets) const {
    if (offsets && offsets->empty())
        throw std::invalid_argument("Offsets must not be empty");
    const auto moving = GridPolygonPartitioning::GetPartitions(m),
               fixed = GridPolygonPartitioning::GetPartitions(f);
    auto fixedDoors = DoorUtils::MergeDoorLines(fd);
    Space result;
    for (const auto& a : DoorUtils::MergeDoorLines(md)) {
        if (!Allows(a.Type, direction, true))
            continue;
        const auto opposite = Line::GetOppositeDirection(a.Line.GetDirection());
        const V axis = a.Line.GetDirectionVector();
        for (const auto& b : fixedDoors) {
            if (b.Line.GetDirection() != opposite || b.Length != a.Length ||
                !Allows(b.Type, direction, false) || !resolver_->AreCompatible(a.DoorSocket, b.DoorSocket))
                continue;
            // All translations for which a possible start on b coincides with
            // a possible end on a. The two doors run in opposite directions.
            auto add = [&](int offset) {
                V delta = axis * a.Length + axis.RotateAroundCenter(-90) * offset;
                Line line(b.Line.From - a.Line.From - delta, b.Line.To - a.Line.To - delta, opposite);
                result.ReverseDoors.push_back({line, b, a});
                AddValid(result.Lines, line, moving, fixed);
            };
            if (!offsets)
                add(0);
            else
                for (int offset : *offsets)
                    add(offset);
        }
    }
    result.Lines = Intersection::RemoveIntersections(result.Lines);
    return result;
}

Space Generator::GetConfigurationSpaceOverCorridor(const Poly& m, const Mode& md, const Poly& f,
                                                   const Mode& fd, const Poly& c, const Mode& cd,
                                                   Dir direction) const {
    return GetConfigurationSpaceOverCorridor(m, md.GetDoors(m), f, fd.GetDoors(f), c, cd.GetDoors(c),
                                             direction);
}
Space Generator::GetConfigurationSpaceOverCorridor(const Poly& m, const DoorLinesGrid2D& md, const Poly& f,
                                                   const DoorLinesGrid2D& fd, const Poly& c,
                                                   const DoorLinesGrid2D& cd, Dir direction) const {
    // The corridor must clear BOTH endpoints. Sum the feasible translations
    // of the two consecutive connections, then exclude overlaps of m and f.
    auto first = GetConfigurationSpace(c, cd, f, fd, direction);
    auto second = GetConfigurationSpace(m, md, c, cd, direction);
    auto moving = GridPolygonPartitioning::GetPartitions(m),
         fixed = GridPolygonPartitioning::GetPartitions(f);
    const auto corridor = GridPolygonPartitioning::GetPartitions(c);
    using Port = std::pair<Line, DoorLineGrid2D>;
    std::vector<Port> entry, exit;
    // Retain port provenance even where different placement ranges intersect.
    // A single merged door range cannot serve both ends of a corridor.
    for (const auto& source : first.ReverseDoors) {
        const auto& line = source.ConfigurationSpaceLine;
        for (const auto& part : detail::Subtract(line, detail::Blocked(corridor, fixed, line)))
            entry.emplace_back(part, source.OtherDoorLine);
    }
    for (const auto& source : second.ReverseDoors) {
        const auto& line = source.ConfigurationSpaceLine;
        for (const auto& part : detail::Subtract(line, detail::Blocked(moving, corridor, line)))
            exit.emplace_back(part, source.DoorLine);
    }
    Lines lines;
    for (const auto& [a, in] : entry)
        for (const auto& [b, out] : exit) {
            if (in == out || (!in.Line.Length && !out.Line.Length && !in.Length && !out.Length &&
                              in.Line.From == out.Line.From))
                continue;
            auto x = a.GetNormalized(), y = b.GetNormalized();
            if (x.Length < y.Length)
                std::swap(x, y);
            if (!y.Length || x.GetDirection() == y.GetDirection()) {
                Line sum(x.From + y.From, x.To + y.To, x.GetDirection());
                AddValid(lines, sum, moving, fixed);
            } else {
                // A perpendicular pair spans a rectangle. Sweep its shorter dimension.
                for (int64_t i = 0; i <= y.Length; ++i)
                    AddValid(lines, x + y.GetNthPoint(int(i)), moving, fixed);
            }
        }
    return {Intersection::RemoveIntersections(lines), {}};
}
Space Generator::GetConfigurationSpaceOverCorridors(const Instance& m, const Instance& f,
                                                    const std::vector<Instance>& corridors,
                                                    Dir direction) const {
    Lines lines;
    for (const auto& c : corridors) {
        auto generated = GetConfigurationSpaceOverCorridor(m.RoomShape, m.DoorLines, f.RoomShape, f.DoorLines,
                                                           c.RoomShape, c.DoorLines, direction);
        lines.insert(lines.end(), generated.Lines.begin(), generated.Lines.end());
    }
    return {Intersection::RemoveIntersections(lines), {}};
}

Space ConfigurationSpacesGrid2D::GetMaximumIntersection(const std::vector<Space>& spaces, int& satisfied) {
    // Sweep the intersections on each candidate line. Counting overlapping
    // intervals avoids enumerating every subset of neighbors at high degree.
    satisfied = 0;
    Lines best;
    for (size_t i = 0; i < spaces.size(); ++i)
        for (const auto& line : spaces[i].Lines) {
            std::vector<std::pair<int64_t, int>> events{{0, 1}, {int64_t(line.Length) + 1, -1}};
            for (size_t j = 0; j < spaces.size(); ++j) {
                if (i == j)
                    continue;
                detail::Intervals ranges;
                for (const auto& other : spaces[j].Lines) {
                    Line hit;
                    if (!Intersection::TryGetIntersection(line, other, hit))
                        continue;
                    int a = line.Contains(hit.From), b = line.Contains(hit.To);
                    ranges.push_back(std::minmax(a, b));
                }
                for (auto [lo, hi] : detail::Merge(std::move(ranges))) {
                    events.emplace_back(lo, 1);
                    events.emplace_back(int64_t(hi) + 1, -1);
                }
            }
            std::sort(events.begin(), events.end());
            int count = 0;
            for (size_t k = 0; k < events.size();) {
                int64_t pos = events[k].first;
                do {
                    count += events[k++].second;
                } while (k < events.size() && events[k].first == pos);
                if (k == events.size() || count < satisfied)
                    continue;
                if (count > satisfied) {
                    best.clear();
                    satisfied = count;
                }
                best.emplace_back(line.GetNthPoint(int(pos)), line.GetNthPoint(int(events[k].first - 1)),
                                  line.GetDirection());
            }
        }
    return {Intersection::RemoveIntersections(best), {}};
}
} // namespace Edgar
