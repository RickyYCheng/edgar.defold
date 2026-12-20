// SPDX-License-Identifier: MIT
#pragma once
#include <edgar/edgar.h>
#include <variant>
extern "C" {
#if defined(EDGAR_STANDALONE_LUA)
#include <lua.h>
#include <lauxlib.h>
#else
#include <dmsdk/lua/lua.h>
#include <dmsdk/lua/lauxlib.h>
#endif
}

namespace Edgar::Bind {

using Id = std::variant<int, std::string>;
using Generator = GraphBasedGeneratorGrid2D<Id>;
using Transform = TransformationGrid2D;
using Direction = OrthogonalLineGrid2D::Direction;

inline constexpr const char* TransformNames[] = {"identity", "rotate90", "rotate180",  "rotate270",
                                                 "mirror_x", "mirror_y", "diagonal13", "diagonal24"};
inline constexpr const char* DirectionNames[] = {"undefined", "top", "right", "bottom", "left"};
inline constexpr const char* DoorTypes[] = {"undirected", "entrance", "exit"};

std::unique_ptr<Generator> ReadGenerator(lua_State* L);
std::optional<int> ReadSeed(lua_State* L, int index);
int ReadBudget(lua_State* L, int index, const char* name, int fallback);
DoorLinesGrid2D ReadDoors(lua_State* L);
ConfigurationSpaceGrid2D ReadSpace(lua_State* L);
} // namespace Edgar::Bind
