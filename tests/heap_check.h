// SPDX-License-Identifier: MIT
#pragma once
#include <cstdio>

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

// Check live CRT allocations after the objects under test are destroyed.
// Warm up before taking the first checkpoint to exclude process-wide caches.
class HeapCheck {
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtMemState before_{};

public:
    HeapCheck() { _CrtMemCheckpoint(&before_); }
    bool Clean() const {
        _CrtMemState after{}, delta{};
        _CrtMemCheckpoint(&after);
        bool changed = _CrtMemDifference(&delta, &before_, &after) != 0;
        if (changed) {
            std::fprintf(stderr,
                         "CRT heap grew by %zu normal blocks (%zu bytes), %zu client blocks (%zu bytes)\n",
                         delta.lCounts[_NORMAL_BLOCK], delta.lSizes[_NORMAL_BLOCK],
                         delta.lCounts[_CLIENT_BLOCK], delta.lSizes[_CLIENT_BLOCK]);
            _CrtMemDumpAllObjectsSince(&before_);
        }
        return !changed && _CrtCheckMemory() != 0;
    }
    static constexpr const char* Mode = "MSVC debug CRT checkpoints";
#else
public:
    bool Clean() const { return true; }
    static constexpr const char* Mode = "ownership checks only (no debug CRT)";
#endif
};
