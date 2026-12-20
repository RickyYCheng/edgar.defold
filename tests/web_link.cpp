// SPDX-License-Identifier: MIT
// Link two copies of the Web adapter. Force longjmp and its catcher to come
// from different translation units, even when the linker prefers one copy.
#include <stdint.h>
#include <stdexcept>

extern "C" {
[[noreturn]] void emscripten_longjmp(uintptr_t, int);
int probe_invoke(int (*fn)(int), int);
}

static uintptr_t target;
static int result;

extern "C" void setThrew(uintptr_t address, int value) {
    target = address;
    result = value;
}

static int JumpFromOtherObject(int value) {
    emscripten_longjmp(42, value);
}

int main() {
    if (probe_invoke(JumpFromOtherObject, 0) != 0 || target != 42 || result != 1)
        return 1;
    if (probe_invoke(JumpFromOtherObject, 7) != 0 || target != 42 || result != 7)
        return 2;
    try {
        probe_invoke([](int) -> int { throw std::domain_error("test"); }, 0);
        return 3;
    } catch (const std::domain_error&) {
        // Ordinary C++ exceptions must pass through the adapter.
    }
    return probe_invoke([](int n) { return n + 1; }, 8) == 9 ? 0 : 4;
}
