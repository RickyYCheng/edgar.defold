// SPDX-License-Identifier: MIT
// Each extension can supply this ABI on its own. Keep all definitions weak and
// identical so a combined engine can select any copy of each entry point.
// Defold 1.14 ships Lua and dlib built with Emscripten's JS setjmp ABI.
// With -fwasm-exceptions the linker provides native EH, so the old invoke_*
// imports must be resolved here. Keep this adapter on the Web target only.
#if defined(__EMSCRIPTEN__) && defined(__wasm_exception_handling__)
#include <stdint.h>
#include <type_traits>

// Weak entry points may come from different translation units. The thrown
// type must have one identity across all copies of the adapter.
namespace DefoldWasmSjljV1 {
struct Jump {
    uintptr_t target;
    int result;
};
} // namespace DefoldWasmSjljV1

namespace {
using DefoldWasmSjljV1::Jump;
// Lua's __wasm_setjmp_test selects the frame. Let other exceptions unwind.
extern "C" void setThrew(uintptr_t, int);
template <class R, class... A> R Protected(R (*fn)(A...), A... args) {
    try {
        return fn(args...);
    } catch (const Jump& jump) {
        setThrew(jump.target, jump.result);
        if constexpr (!std::is_void_v<R>)
            return R{};
    }
}
} // namespace

extern "C" {
[[noreturn, gnu::weak]] void emscripten_longjmp(uintptr_t buffer, int code) {
    throw Jump{buffer, code ? code : 1};
}
// Emscripten signatures encode the result, then parameters (i32, i64, void).
[[gnu::weak]] void invoke_vi(void (*fn)(int), int a) {
    return Protected(fn, a);
}
[[gnu::weak]] void invoke_vii(void (*fn)(int, int), int a, int b) {
    return Protected(fn, a, b);
}
[[gnu::weak]] void invoke_viii(void (*fn)(int, int, int), int a, int b, int c) {
    return Protected(fn, a, b, c);
}
[[gnu::weak]] void invoke_viiii(void (*fn)(int, int, int, int), int a, int b, int c, int d) {
    return Protected(fn, a, b, c, d);
}
[[gnu::weak]] void invoke_viiiii(void (*fn)(int, int, int, int, int), int a, int b, int c, int d, int e) {
    return Protected(fn, a, b, c, d, e);
}
[[gnu::weak]] int invoke_ii(int (*fn)(int), int a) {
    return Protected(fn, a);
}
[[gnu::weak]] int invoke_iii(int (*fn)(int, int), int a, int b) {
    return Protected(fn, a, b);
}
[[gnu::weak]] int invoke_iiii(int (*fn)(int, int, int), int a, int b, int c) {
    return Protected(fn, a, b, c);
}
[[gnu::weak]] int64_t invoke_ji(int64_t (*fn)(int), int a) {
    return Protected(fn, a);
}
[[gnu::weak]] int64_t invoke_jii(int64_t (*fn)(int, int), int a, int b) {
    return Protected(fn, a, b);
}
}
#endif
