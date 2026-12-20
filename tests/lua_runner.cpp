// SPDX-License-Identifier: MIT
#include "../edgar/src/bind/lua_api.h"
#include "heap_check.h"
#include <cstdlib>
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

namespace {
struct Allocations {
    size_t bytes = 0, blocks = 0;
    static void* Reallocate(void* ctx, void* ptr, size_t oldSize, size_t newSize) {
        auto& state = *static_cast<Allocations*>(ctx);
        bool fresh = ptr == nullptr;
        if (newSize == 0) {
            if (!fresh) {
                --state.blocks;
                state.bytes -= oldSize;
            }
            std::free(ptr);
            return nullptr;
        }
        void* result = std::realloc(ptr, newSize);
        if (result) {
            if (fresh)
                ++state.blocks;
            else
                state.bytes -= oldSize;
            state.bytes += newSize;
        }
        return result;
    }
};

bool Run(const char* script) {
    Allocations allocations;
    lua_State* L = lua_newstate(Allocations::Reallocate, &allocations);
    if (!L)
        return false;
    luaL_openlibs(L);
    Edgar::Bind::Register(L);
    Edgar::Bind::Register(L);
    bool failed = lua_gettop(L) != 0 || luaL_dofile(L, script);
    if (failed)
        std::fprintf(stderr, "%s\n", lua_tostring(L, -1) ? lua_tostring(L, -1) : "Unbalanced Lua stack");
    lua_close(L);
    if (allocations.bytes || allocations.blocks) {
        std::fprintf(stderr, "Lua leaked %zu blocks (%zu bytes)\n", allocations.blocks, allocations.bytes);
        return false;
    }
    return !failed;
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    if (!Run(argv[1]))
        return 1;
    HeapCheck heap;
    for (int i = 0; i < 4; ++i)
        if (!Run(argv[1]))
            return 1;
    if (!heap.Clean())
        return 1;
    std::printf("5 Lua states closed with zero outstanding allocations, %s\n", HeapCheck::Mode);
}
