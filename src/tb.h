#pragma once

#include <string>

#include "types.h"
#include "../external/singularity/src/move.h"
#include "globals.h"

enum class TableProbe {
    FAILED,
    WIN,
    DRAW,
    LOSS
};

namespace tb {
    extern i32 pieces;

    void set_path(const std::string& path);

    void free();


    TableProbe probe_pos(const chess::Board& board);

    TableProbe probe_root(chess::MoveList& root_moves, const chess::Board& board, bool is_repeated);
}

struct TBManager {
    ~TBManager() {
        if (tb_enabled)
            tb::free();
    }
};