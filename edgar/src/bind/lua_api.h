// SPDX-License-Identifier: MIT
#pragma once

struct lua_State;

namespace Edgar::Bind {
// Installs the global edgar module in this Lua 5.1 state. Stack-neutral.
void Register(lua_State* L);
} // namespace Edgar::Bind
