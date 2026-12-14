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
    extern i32 PIECES;

    void setPath(const std::string& path);

    void free();


    TableProbe probePos(const chess::Board& board);

    TableProbe probeRoot(chess::MoveList& rootMoves, const chess::Board& board, bool isRepeated);
}

struct TBManager {
    ~TBManager() {
        if (tbEnabled)
            tb::free();
    }
};