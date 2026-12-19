// SPDX-License-Identifier: MIT
#pragma once
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace test {
struct Case {
    const char* name;
    void (*run)();
    static std::vector<Case>& all() {
        static std::vector<Case> cases;
        return cases;
    }
    Case(const char* name, void (*run)()) : name(name), run(run) { all().push_back(*this); }
};
inline size_t checks = 0;
inline void check(bool value, const char* expression, const char* file, int line) {
    ++checks;
    if (!value)
        throw std::runtime_error(std::string(file) + ":" + std::to_string(line) + "  " + expression);
}
} // namespace test
#define TEST(name)                                                                                           \
    static void name();                                                                                      \
    static test::Case case_##name(#name, name);                                                              \
    static void name()
#define CHECK(...) test::check(bool((__VA_ARGS__)), #__VA_ARGS__, __FILE__, __LINE__)
#define THROWS_AS(e, ...)                                                                                    \
    do {                                                                                                     \
        bool caught = false;                                                                                 \
        try {                                                                                                \
            (void)(__VA_ARGS__);                                                                             \
        } catch (const e&) {                                                                                 \
            caught = true;                                                                                   \
        }                                                                                                    \
        CHECK(caught);                                                                                       \
    } while (false)
#define THROWS(...) THROWS_AS(std::exception, __VA_ARGS__)
