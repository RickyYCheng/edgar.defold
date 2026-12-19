// SPDX-License-Identifier: MIT
#include <bind/lua_api.h>
#include "lua_values.h"
#include <new>

namespace Edgar::Bind {
namespace {
constexpr char GeneratorType[] = "edgar.generator";

void Push(lua_State* L, const std::string& value) {
    lua_pushlstring(L, value.data(), value.size());
}
void Push(lua_State* L, const Id& id) {
    if (const auto* n = std::get_if<int>(&id))
        lua_pushinteger(L, *n);
    else
        Push(L, std::get<std::string>(id));
}
void Set(lua_State* L, const char* field, const char* value) {
    lua_pushstring(L, value);
    lua_setfield(L, -2, field);
}
void Set(lua_State* L, const char* field, int64_t value) {
    lua_pushnumber(L, lua_Number(value));
    lua_setfield(L, -2, field);
}
void Push(lua_State* L, Vector2Int p) {
    lua_createtable(L, 0, 2);
    Set(L, "x", p.X);
    Set(L, "y", p.Y);
}
void Push(lua_State* L, const OrthogonalLineGrid2D& line) {
    lua_createtable(L, 0, 3);
    Push(L, line.From);
    lua_setfield(L, -2, "from");
    Push(L, line.To);
    lua_setfield(L, -2, "to");
    Set(L, "direction", DirectionNames[int(line.GetDirection())]);
}
void PushDoorProperties(lua_State* L, const DoorSocketPtr& socket, DoorType type) {
    Set(L, "type", DoorTypes[int(type)]);
    if (socket && socket->GetName()) {
        Push(L, *socket->GetName());
        lua_setfield(L, -2, "socket");
    }
}
void Push(lua_State* L, const LayoutRoomGrid2D<Id>& room) {
    lua_createtable(L, 0, 7);
    Push(L, room.Room);
    lua_setfield(L, -2, "id");
    Push(L, room.RoomTemplate.Name);
    lua_setfield(L, -2, "room_template");
    Set(L, "transformation", TransformNames[int(room.Transformation)]);
    lua_pushboolean(L, room.IsCorridor);
    lua_setfield(L, -2, "is_corridor");
    Push(L, room.Position);
    lua_setfield(L, -2, "position");
    const auto& outline = room.Outline.GetPoints();
    lua_createtable(L, int(outline.size()), 0);
    int index = 0;
    for (auto point : outline) {
        Push(L, point);
        lua_rawseti(L, -2, ++index);
    }
    lua_setfield(L, -2, "outline");
    lua_createtable(L, int(room.Doors.size()), 0);
    index = 0;
    for (const auto& door : room.Doors) {
        lua_createtable(L, 0, 5);
        Push(L, door.FromRoom);
        lua_setfield(L, -2, "from_room");
        Push(L, door.ToRoom);
        lua_setfield(L, -2, "to_room");
        Push(L, door.DoorLine);
        lua_setfield(L, -2, "door_line");
        PushDoorProperties(L, door.Socket, door.Type);
        lua_rawseti(L, -2, ++index);
    }
    lua_setfield(L, -2, "doors");
}
void Push(lua_State* L, const LayoutGrid2D<Id>& layout) {
    lua_createtable(L, 0, 2);
    lua_createtable(L, int(layout.Rooms.size()), 0);
    int rooms = lua_gettop(L);
    lua_createtable(L, 0, int(layout.Rooms.size()));
    int byId = lua_gettop(L);
    int index = 0;
    for (const auto& room : layout.Rooms) {
        Push(L, room.Room);
        Push(L, room);
        lua_pushvalue(L, -1);
        lua_rawseti(L, rooms, ++index);
        lua_rawset(L, byId);
    }
    lua_setfield(L, -3, "by_id");
    lua_setfield(L, -2, "rooms");
}

int PushResult(lua_State* L, const LayoutGrid2D<Id>& layout, const GeneratorRun& run) {
    constexpr const char* statuses[] = {"success",    "no_solution", "iteration_limit",
                                        "time_limit", "cancelled",   "running"};
    auto status = statuses[int(run.Status)];
    if (layout) {
        Push(L, layout);
        lua_pushnil(L);
    } else {
        lua_pushnil(L);
        if (run.Status == GenerationStatus::Running)
            lua_pushnil(L);
        else
            lua_pushstring(L, status);
    }
    lua_createtable(L, 0, 4);
    Set(L, "status", status);
    Set(L, "time_ms", run.Time);
    Set(L, "iterations", run.Iterations);
    Set(L, "restarts", run.Restarts);
    return 3;
}

int Generate(lua_State* L, Generator& generator) {
    GeneratorRun run;
    auto layout = generator.GenerateLayout(run);
    return PushResult(L, layout, run);
}

// Lua owns the handle. Keep its pointer null until construction completes,
// and clear it on release so a repeated finalizer is harmless.
struct Handle {
    Generator* instance;
};
Handle* GetHandle(lua_State* L) {
    if (lua_type(L, 1) != LUA_TUSERDATA || lua_objlen(L, 1) != sizeof(Handle) || !lua_getmetatable(L, 1))
        return nullptr;
    luaL_getmetatable(L, GeneratorType);
    bool valid = lua_rawequal(L, -1, -2) != 0;
    lua_pop(L, 2);
    return valid ? static_cast<Handle*>(lua_touserdata(L, 1)) : nullptr;
}
Generator& Self(lua_State* L) {
    auto* handle = GetHandle(L);
    if (!handle || !handle->instance)
        throw std::invalid_argument("Expected an edgar generator");
    return *handle->instance;
}
int Collect(lua_State* L) {
    if (auto* handle = GetHandle(L)) {
        delete handle->instance;
        handle->instance = nullptr;
    }
    return 0;
}
int NewGenerator(lua_State* L) {
    lua_settop(L, 2);
    auto* handle = new (lua_newuserdata(L, sizeof(Handle))) Handle{nullptr};
    luaL_getmetatable(L, GeneratorType);
    lua_setmetatable(L, -2);
    handle->instance = ReadGenerator(L).release();
    return 1;
}
int GenerateOnce(lua_State* L) {
    lua_settop(L, 2);
    auto generator = ReadGenerator(L);
    return Generate(L, *generator);
}
int GenerateLayout(lua_State* L) {
    auto& generator = Self(L);
    if (auto seed = ReadSeed(L, 2))
        generator.InjectRandomGenerator(*seed);
    return Generate(L, generator);
}
int BeginGeneration(lua_State* L) {
    auto& generator = Self(L);
    if (auto seed = ReadSeed(L, 2))
        generator.InjectRandomGenerator(*seed);
    generator.BeginGeneration();
    lua_pushboolean(L, 1);
    return 1;
}
int Step(lua_State* L) {
    auto& generator = Self(L);
    int iterations = ReadBudget(L, 2, "iterations", 64);
    int milliseconds = ReadBudget(L, 3, "milliseconds", 0);
    auto step = generator.Step(iterations, std::chrono::milliseconds(milliseconds));
    return PushResult(L, step.Layout, step.Run);
}
int IsGenerating(lua_State* L) {
    lua_pushboolean(L, Self(L).IsGenerating());
    return 1;
}
int CancelGeneration(lua_State* L) {
    auto& generator = Self(L);
    lua_pushboolean(L, generator.IsGenerating());
    generator.CancelGeneration();
    return 1;
}
int InjectRandom(lua_State* L) {
    auto seed = ReadSeed(L, 2);
    if (!seed)
        throw std::invalid_argument("Expected an integer seed");
    Self(L).InjectRandomGenerator(*seed);
    lua_pushboolean(L, 1);
    return 1;
}
int GetDoors(lua_State* L) {
    auto doors = ReadDoors(L);
    lua_createtable(L, int(doors.size()), 0);
    int index = 0;
    for (const auto& door : doors) {
        Push(L, door.Line);
        Set(L, "length", door.Length);
        PushDoorProperties(L, door.DoorSocket, door.Type);
        lua_rawseti(L, -2, ++index);
    }
    return 1;
}
int GetSpace(lua_State* L) {
    lua_settop(L, 3);
    auto space = ReadSpace(L);
    lua_createtable(L, int(space.Lines.size()), 0);
    int index = 0;
    for (const auto& line : space.Lines) {
        Push(L, line);
        lua_rawseti(L, -2, ++index);
    }
    return 1;
}

// Convert C++ validation errors only after the parser has unwound. Calling
// luaL_error inside a constructor would jump past live C++ destructors.
template <int (*Function)(lua_State*)> int Guard(lua_State* L) {
    if (!lua_checkstack(L, 40)) {
        lua_pushnil(L);
        lua_pushliteral(L, "Insufficient Lua stack");
        return 2;
    }
    try {
        return Function(L);
    } catch (const std::exception& error) {
        lua_settop(L, 0);
        lua_pushnil(L);
        lua_pushstring(L, error.what());
        return 2;
    }
}
const luaL_Reg Functions[] = {{"generate", Guard<GenerateOnce>},
                              {"new_generator", Guard<NewGenerator>},
                              {"get_doors", Guard<GetDoors>},
                              {"get_configuration_space", Guard<GetSpace>},
                              {nullptr, nullptr}};
const luaL_Reg Methods[] = {{"generate_layout", Guard<GenerateLayout>},
                            {"begin_generation", Guard<BeginGeneration>},
                            {"step", Guard<Step>},
                            {"is_generating", Guard<IsGenerating>},
                            {"cancel_generation", Guard<CancelGeneration>},
                            {"inject_random_generator", Guard<InjectRandom>},
                            {nullptr, nullptr}};
} // namespace

void Register(lua_State* L) {
    if (luaL_newmetatable(L, GeneratorType)) {
        lua_pushcfunction(L, Collect);
        lua_setfield(L, -2, "__gc");
        Set(L, "__metatable", GeneratorType);
        lua_newtable(L);
        luaL_register(L, nullptr, Methods);
        lua_setfield(L, -2, "__index");
    }
    lua_pop(L, 1);
    luaL_register(L, "edgar", Functions);
    lua_pop(L, 1);
}
} // namespace Edgar::Bind
