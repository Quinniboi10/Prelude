#pragma once

#include <string>

#include "config.h"
#include "types.h"

#include "../external/singularity/src/move.h"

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
        if (prelude_config.tb_enabled)
            tb::free();
    }
};