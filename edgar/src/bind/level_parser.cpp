// SPDX-License-Identifier: MIT
#include "lua_values.h"
#include <cmath>
#include <map>

namespace Edgar::Bind {
namespace {

// Absolute stack indices are stable while nested tables are read. Every child
// owns its slot until the end of its scope. Use raw access so input metatables
// cannot call Lua while the C++ parser is holding partially built objects.
class Value {
    lua_State* L;
    int index;
    std::string path;
    bool pop;

    [[noreturn]] void Expected(const char* type) const {
        throw std::invalid_argument(path + " must be " + type);
    }

public:
    Value(lua_State* L, int index, std::string path, bool pop = false)
        : L(L), index(index), path(std::move(path)), pop(pop) {}
    Value(const Value&) = delete;
    Value& operator=(const Value&) = delete;
    ~Value() {
        if (pop)
            lua_settop(L, index - 1);
    }

    bool Missing() const { return lua_isnoneornil(L, index); }
    void Table() const {
        if (!lua_istable(L, index))
            Expected("a table");
    }
    Value operator[](const char* name) const {
        Table();
        lua_pushstring(L, name);
        lua_rawget(L, index);
        return {L, lua_gettop(L), path + "." + name, true};
    }
    Value operator[](int i) const {
        Table();
        lua_rawgeti(L, index, i);
        return {L, lua_gettop(L), path + "[" + std::to_string(i) + "]", true};
    }
    int Integer() const {
        if (lua_type(L, index) != LUA_TNUMBER)
            Expected("an integer");
        const double v = lua_tonumber(L, index);
        if (!(v >= INT32_MIN && v <= INT32_MAX && std::trunc(v) == v))
            Expected("a 32-bit integer");
        return int(v);
    }
    int Integer(int fallback) const { return Missing() ? fallback : Integer(); }
    bool Boolean(bool fallback) const {
        if (Missing())
            return fallback;
        if (!lua_isboolean(L, index))
            Expected("a boolean");
        return lua_toboolean(L, index) != 0;
    }
    std::string String() const {
        if (lua_type(L, index) != LUA_TSTRING)
            Expected("a string");
        size_t n;
        auto* str = lua_tolstring(L, index, &n);
        if (n == 0)
            Expected("a non-empty string");
        return std::string(str, n);
    }
    Id RoomId() const {
        if (lua_type(L, index) == LUA_TNUMBER)
            return Integer();
        if (lua_type(L, index) != LUA_TSTRING)
            Expected("an integer or string room id");
        return String();
    }
    Vector2Int Point() const {
        if (!(*this)["x"].Missing())
            return {(*this)["x"].Integer(), (*this)["y"].Integer()};
        if (Count() != 2)
            Expected("a point {x, y} or {x=..., y=...}");
        return {(*this)[1].Integer(), (*this)[2].Integer()};
    }
    template <class E, size_t N> E Enum(const char* const (&names)[N]) const {
        auto s = String();
        for (size_t i = 0; i < N; ++i)
            if (s == names[i])
                return E(i);
        throw std::invalid_argument(path + " has unknown value '" + s + "'");
    }
    template <class E, size_t N> E Enum(const char* const (&names)[N], E fallback) const {
        return Missing() ? fallback : Enum<E>(names);
    }
    template <class F> void Fields(F fn) const {
        Table();
        lua_pushnil(L);
        while (lua_next(L, index)) {
            Value key(L, lua_gettop(L) - 1, path + " key");
            auto name = key.String();
            Value item(L, lua_gettop(L), path + "." + name, true);
            fn(name, item);
        }
    }
    int Count() const {
        Table();
        // Lua 5.1's length operator is ambiguous on arrays with holes.
        size_t n = lua_objlen(L, index);
        if (n >= size_t(INT32_MAX))
            Expected("a smaller array");
        size_t count = 0;
        lua_pushnil(L);
        while (lua_next(L, index)) {
            int key = Value(L, lua_gettop(L) - 1, path + " key").Integer();
            if (key < 1 || size_t(key) > n)
                Expected("a dense array starting at 1");
            ++count;
            lua_pop(L, 1);
        }
        if (count != n)
            Expected("a dense array starting at 1");
        return int(n);
    }
    template <class F> void Each(F fn) const {
        int count = Count();
        for (int i = 1; i <= count; ++i)
            fn((*this)[i]);
    }
};

using Repeat = RoomTemplateRepeatMode;
constexpr const char* RepeatNames[] = {"allow_repeat", "no_immediate", "no_repeat"};
std::optional<Repeat> ReadRepeat(const Value& value) {
    if (value.Missing())
        return {};
    return value.Enum<Repeat>(RepeatNames);
}

PolygonGrid2D Outline(const Value& value) {
    auto outline = value["outline"];
    if (outline.Missing())
        return PolygonGrid2D::GetRectangle(value["width"].Integer(), value["height"].Integer());
    if (!value["width"].Missing() || !value["height"].Missing())
        throw std::invalid_argument("Specify either outline or width and height");
    std::vector<Vector2Int> vertices;
    outline.Each([&](const Value& v) { vertices.push_back(v.Point()); });
    return PolygonGrid2D(std::move(vertices));
}

class Parser {
    std::map<std::string, RoomTemplateGrid2D> templates;
    std::map<std::string, DoorSocketPtr> sockets;
    DoorSocketPtr Socket(const Value& v) {
        if (v.Missing())
            return {};
        auto name = v.String();
        auto& socket = sockets[name];
        if (!socket)
            socket = std::make_shared<NamedDoorSocket>(name);
        return socket;
    }
    std::shared_ptr<const IDoorModeGrid2D> Mode(const Value& value) {
        auto doors = value["doors"];
        auto lines = value["door_lines"];
        if (doors.Missing() && lines.Missing())
            return std::make_shared<SimpleDoorModeGrid2D>(value["door_length"].Integer(1),
                                                          value["corner_distance"].Integer(0),
                                                          Socket(value["socket"]));
        if (!value["door_length"].Missing() || !value["corner_distance"].Missing() ||
            !value["socket"].Missing())
            throw std::invalid_argument("Manual doors use length and socket on each entry");
        auto mode = std::make_shared<ManualDoorModeGrid2D>();
        if (!doors.Missing())
            doors.Each([&](const Value& d) {
                mode->Doors.emplace_back(d["from"].Point(), d["to"].Point(), Socket(d["socket"]),
                                         d["type"].Enum(DoorTypes, DoorType::Undirected));
            });
        if (!lines.Missing())
            lines.Each([&](const Value& d) {
                OrthogonalLineGrid2D line(d["from"].Point(), d["to"].Point(),
                                          d["direction"].Enum(DirectionNames, Direction::Undefined));
                mode->DoorLines.emplace_back(line, d["length"].Integer(), Socket(d["socket"]),
                                             d["type"].Enum(DoorTypes, DoorType::Undirected));
            });
        return mode;
    }
    const RoomTemplateGrid2D& Lookup(const Value& v) const {
        auto key = v.String();
        auto it = templates.find(key);
        if (it == templates.end())
            throw std::invalid_argument("Unknown room template '" + key + "'");
        return it->second;
    }

public:
    RoomTemplateGrid2D ReadTemplate(const Value& v, const std::string& name) {
        std::vector<Transform> transforms;
        auto allowed = v["transformations"];
        if (allowed.Missing())
            transforms.push_back(Transform::Identity);
        else
            allowed.Each([&](const Value& t) { transforms.push_back(t.Enum<Transform>(TransformNames)); });
        return {Outline(v), Mode(v), name, ReadRepeat(v["repeat_mode"]), std::move(transforms)};
    }
    LevelDescriptionGrid2D<Id> ReadLevel(const Value& v) {
        LevelDescriptionGrid2D<Id> level;
        if (!v["name"].Missing())
            level.Name = v["name"].String();
        level.MinimumRoomDistance = v["minimum_room_distance"].Integer(0);
        if (!v["repeat_mode_default"].Missing())
            level.RoomTemplateRepeatModeDefault = ReadRepeat(v["repeat_mode_default"]);
        level.RoomTemplateRepeatModeOverride = ReadRepeat(v["repeat_mode_override"]);
        v["templates"].Fields(
            [&](const std::string& name, const Value& t) { templates.emplace(name, ReadTemplate(t, name)); });
        v["rooms"].Each([&](const Value& r) {
            std::vector<RoomTemplateGrid2D> choices;
            r["templates"].Each([&](const Value& t) { choices.push_back(Lookup(t)); });
            level.AddRoom(r["id"].RoomId(), {r["is_corridor"].Boolean(false), std::move(choices)});
        });
        auto edges = v["connections"];
        if (!edges.Missing())
            edges.Each([&](const Value& e) {
                if (e.Count() != 2)
                    throw std::invalid_argument("A connection must contain two room ids");
                level.AddConnection(e[1].RoomId(), e[2].RoomId());
            });
        auto constraints = v["constraints"];
        if (!constraints.Missing())
            constraints.Each([&](const Value& c) {
                std::optional<Vector2Int> position;
                if (!c["position"].Missing())
                    position = c["position"].Point();
                level.Constraints.push_back({c["room"].RoomId(), position, Lookup(c["template"]),
                                             c["transformation"].Enum(TransformNames, Transform::Identity)});
            });
        auto clusters = v["clusters"];
        if (!clusters.Missing())
            clusters.Each([&](const Value& c) {
                auto& group = level.Clusters.emplace_back();
                c.Each([&](const Value& r) { group.push_back(r.RoomId()); });
            });
        return level;
    }
};

GraphBasedGeneratorConfiguration<Id> ReadOptions(const Value& v) {
    GraphBasedGeneratorConfiguration<Id> config;
    config.RoomsCanTouch = v["rooms_can_touch"].Boolean(config.RoomsCanTouch);
    if (!v["max_iterations"].Missing())
        config.EarlyStopIfIterationsExceeded = v["max_iterations"].Integer();
    if (!v["max_time_ms"].Missing())
        config.EarlyStopIfTimeExceeded = std::chrono::milliseconds(v["max_time_ms"].Integer());
    config.MaxRestarts = v["max_restarts"].Integer(config.MaxRestarts);
    config.RepeatModeOverride = ReadRepeat(v["repeat_mode_override"]);
    config.ThrowIfRepeatModeNotSatisfied = v["strict_repeat"].Boolean(false);
    config.OptimizeCorridorConstraints = v["optimize_corridor_constraints"].Boolean(false);
    config.SimulatedAnnealingMaxBranching = v["max_branching"].Integer(config.SimulatedAnnealingMaxBranching);
    auto annealing = v["annealing"];
    if (!annealing.Missing()) {
        SimulatedAnnealingConfiguration a;
        a.Cycles = annealing["cycles"].Integer(a.Cycles);
        a.TrialsPerCycle = annealing["trials_per_cycle"].Integer(a.TrialsPerCycle);
        a.MaxIterationsWithoutSuccess =
            annealing["max_iterations_without_success"].Integer(a.MaxIterationsWithoutSuccess);
        a.MaxStageTwoFailures = annealing["max_stage_two_failures"].Integer(a.MaxStageTwoFailures);
        a.HandleTreesGreedily = annealing["handle_trees_greedily"].Boolean(a.HandleTreesGreedily);
        config.SimulatedAnnealingConfiguration = a;
    }
    auto decomposition = v["chain_decomposition"];
    if (!decomposition.Missing()) {
        auto& d = config.ChainDecompositionConfiguration;
        d.MaxTreeSize = decomposition["max_tree_size"].Integer(d.MaxTreeSize);
        d.MergeSmallChains = decomposition["merge_small_chains"].Boolean(d.MergeSmallChains);
        d.StartTreeWithMultipleVertices =
            decomposition["start_tree_with_multiple_vertices"].Boolean(d.StartTreeWithMultipleVertices);
        d.PreferSmallCycles = decomposition["prefer_small_cycles"].Boolean(d.PreferSmallCycles);
        constexpr const char* strategies[] = {"breadth_first", "depth_first"};
        d.TreeComponentStrategy =
            decomposition["tree_component_strategy"].Enum(strategies, d.TreeComponentStrategy);
    }
    auto chains = v["chains"];
    if (!chains.Missing())
        chains.Each([&](const Value& c) {
            std::vector<Id> ids;
            c["nodes"].Each([&](const Value& v) { ids.push_back(v.RoomId()); });
            config.Chains.emplace_back(std::move(ids), int(config.Chains.size()),
                                       c["is_from_face"].Boolean(false));
        });
    return config;
}
} // namespace

std::unique_ptr<Generator> ReadGenerator(lua_State* L) {
    auto level = Parser().ReadLevel(Value(L, 1, "level"));
    Value options(L, 2, "options");
    if (options.Missing())
        return std::make_unique<Generator>(level);
    auto config = ReadOptions(options);
    std::unique_ptr<Generator> generator;
    if (options["recursive"].Boolean(false))
        generator = std::make_unique<RecursiveGraphBasedGeneratorGrid2D<Id>>(level, config);
    else
        generator = std::make_unique<Generator>(level, config);
    if (!options["seed"].Missing())
        generator->InjectRandomGenerator(options["seed"].Integer());
    return generator;
}
std::optional<int> ReadSeed(lua_State* L, int index) {
    Value v(L, index, "seed");
    if (v.Missing())
        return {};
    return v.Integer();
}
int ReadBudget(lua_State* L, int index, const char* name, int fallback) {
    return Value(L, index, name).Integer(fallback);
}
DoorLinesGrid2D ReadDoors(lua_State* L) {
    auto t = Parser().ReadTemplate(Value(L, 1, "template"), "template");
    return t.Doors->GetDoors(t.Outline);
}
ConfigurationSpaceGrid2D ReadSpace(lua_State* L) {
    Parser parser;
    auto moving = parser.ReadTemplate(Value(L, 1, "moving"), "moving");
    auto fixed = parser.ReadTemplate(Value(L, 2, "fixed"), "fixed");
    Value opts(L, 3, "options");
    using D = ConfigurationSpaceDirection;
    constexpr const char* directions[] = {"from_fixed_to_moving", "from_moving_to_fixed", "undirected"};
    auto direction = opts.Missing() ? D::Undirected : opts["direction"].Enum(directions, D::Undirected);
    ConfigurationSpacesGenerator spaces;
    if (!opts.Missing() && !opts["corridor"].Missing()) {
        auto hall = parser.ReadTemplate(opts["corridor"], "corridor");
        return spaces.GetConfigurationSpaceOverCorridor(moving.Outline, *moving.Doors, fixed.Outline,
                                                        *fixed.Doors, hall.Outline, *hall.Doors, direction);
    }
    return spaces.GetConfigurationSpace(moving.Outline, *moving.Doors, fixed.Outline, *fixed.Doors,
                                        direction);
}
} // namespace Edgar::Bind
