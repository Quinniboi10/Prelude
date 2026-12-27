#pragma once

#include <cstddef>
#include <span>

namespace chess {
    class Board;
}

namespace analyst {
    // Calibrated Analyst 1 mean across the 50 positions in search::bench().
    constexpr double MEAN_COMPLEXITY = 0.3609963245;

    [[nodiscard]] bool load(std::span<const std::byte> bytes);
    [[nodiscard]] float complexity(const chess::Board& board);

    // Only the soft deadline changes. The hard deadline is still enforced during search.
    constexpr double time_multiplier(double p) {
        if (p <= MEAN_COMPLEXITY)
            return 0.5 + 0.5 * (p / MEAN_COMPLEXITY);
        return 1.0 + (p - MEAN_COMPLEXITY) / (1.0 - MEAN_COMPLEXITY);
    }

    static_assert(time_multiplier(0.0) == 0.5);
    static_assert(time_multiplier(MEAN_COMPLEXITY) == 1.0);
    static_assert(time_multiplier(1.0) == 2.0);
}
