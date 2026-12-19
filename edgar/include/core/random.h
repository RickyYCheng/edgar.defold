// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace Edgar {

// Seeded subtractive sequence used by System.Random(int). Keep the state on
// the generator so instances and repeated calls do not share a global RNG.
class Random {
    std::array<int, 56> table_{};
    int a_ = 0, b_ = 21;

public:
    explicit Random(int seed) {
        int value = seed == INT32_MIN ? INT32_MAX : (seed < 0 ? -seed : seed);
        int64_t prev = 161803398LL - value;
        table_[55] = int(prev);
        int64_t next = 1;
        for (int i = 1; i < 55; ++i) {
            int index = (21 * i) % 55;
            table_[index] = int(next);
            next = prev - next;
            if (next < 0)
                next += INT32_MAX;
            prev = table_[index];
        }
        for (int k = 0; k < 4; ++k)
            for (int i = 1; i < 56; ++i) {
                int64_t diff = int64_t(table_[i]) - table_[1 + (i + 30) % 55];
                // Match the unchecked 32-bit subtraction of the seeded .NET generator.
                if (diff > INT32_MAX)
                    diff -= 4294967296LL;
                if (diff < INT32_MIN)
                    diff += 4294967296LL;
                if (diff < 0)
                    diff += INT32_MAX;
                table_[i] = int(diff);
            }
    }
    int Next() {
        if (++a_ >= 56)
            a_ = 1;
        if (++b_ >= 56)
            b_ = 1;
        int v = table_[a_] - table_[b_];
        if (v == INT32_MAX)
            --v;
        if (v < 0)
            v += INT32_MAX;
        return table_[a_] = v;
    }
    double NextDouble() { return Next() * (1.0 / INT32_MAX); }
    int Next(int exclusiveMax) {
        if (exclusiveMax < 0)
            throw std::invalid_argument("Negative random range");
        return int(NextDouble() * exclusiveMax);
    }
    size_t Index(size_t count) {
        if (!count)
            throw std::invalid_argument("Empty random range");
        if (count <= size_t(INT32_MAX))
            return size_t(Next(int(count)));
        return size_t((uint64_t(Next()) * INT32_MAX + Next()) % count);
    }
    template <class Sequence> void Shuffle(Sequence& values) {
        for (size_t i = values.size(); i > 1; --i)
            std::swap(values[i - 1], values[Index(i)]);
    }
};
} // namespace Edgar
