#pragma once

#include <algorithm>
#include <array>

#include "config.h"

#include "../external/singularity/src/move.h"
#include "../external/singularity/src/numbers.h"

struct PVList {
    std::array<chess::Move, MAX_PLY> moves;
    u32 length;

    PVList() {
        length = 0;
    }

    void update(chess::Move move, const PVList& child) {
        moves[0] = move;
        std::copy(child.moves.begin(), child.moves.begin() + child.length, moves.begin() + 1);

        length = child.length + 1;

        traced_assert(length == 1 || moves[0] != moves[1]);
    }

    auto begin() {
        return moves.begin();
    }
    auto begin() const {
        return moves.begin();
    }
    auto end() {
        return moves.begin() + length;
    }
    auto end() const {
        return moves.begin() + length;
    }

    auto& operator=(const PVList& other) {
        std::copy(other.moves.begin(), other.moves.begin() + other.length, moves.begin());
        length = other.length;

        return *this;
    }
};