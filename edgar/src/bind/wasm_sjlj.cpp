// SPDX-License-Identifier: MIT
// Defold 1.14 ships Lua and dlib built with Emscripten's JS setjmp ABI.
// With -fwasm-exceptions the linker provides native EH, so the old invoke_*
// imports must be resolved here. Keep this adapter on the Web target only.
#if defined(__EMSCRIPTEN__) && defined(__wasm_exception_handling__)
#include <stdint.h>
#include <type_traits>

namespace {
// Preserve the jump buffer and return value across a protected call. Lua's
// generated __wasm_setjmp_test still decides which frame handles the jump.
// Only intercept our own transfer. Normal C++ exceptions must keep unwinding.
struct Jump {
    uintptr_t target;
    int result;
};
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
[[noreturn]] void emscripten_longjmp(uintptr_t buffer, int code) {
    throw Jump{buffer, code ? code : 1};
}
// Emscripten signatures encode the result, then parameters (i32, i64, void).
void invoke_vi(void (*fn)(int), int a) {
    return Protected(fn, a);
}
void invoke_vii(void (*fn)(int, int), int a, int b) {
    return Protected(fn, a, b);
}
void invoke_viii(void (*fn)(int, int, int), int a, int b, int c) {
    return Protected(fn, a, b, c);
}
void invoke_viiii(void (*fn)(int, int, int, int), int a, int b, int c, int d) {
    return Protected(fn, a, b, c, d);
}
void invoke_viiiii(void (*fn)(int, int, int, int, int), int a, int b, int c, int d, int e) {
    return Protected(fn, a, b, c, d, e);
}
int invoke_ii(int (*fn)(int), int a) {
    return Protected(fn, a);
}
int invoke_iii(int (*fn)(int, int), int a, int b) {
    return Protected(fn, a, b);
}
int invoke_iiii(int (*fn)(int, int, int), int a, int b, int c) {
    return Protected(fn, a, b, c);
}
int64_t invoke_ji(int64_t (*fn)(int), int a) {
    return Protected(fn, a);
}
int64_t invoke_jii(int64_t (*fn)(int, int), int a, int b) {
    return Protected(fn, a, b);
}
}
#endif
