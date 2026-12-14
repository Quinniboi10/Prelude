#pragma once

#include <array>

#include "types.h"
#include "config.h"
#include "../external/singularity/src/move.h"

using Accumulator = std::array<i16, HL_SIZE>;

struct AccumulatorPair {
    alignas(32) Accumulator white;
    alignas(32) Accumulator black;

    void resetAccumulators(const chess::Board& board);

    void update(const chess::Board& board, const chess::Move m, const chess::PieceType toPT);

    void addSub(chess::Color stm, chess::Square add, chess::PieceType addPT, chess::Square sub, chess::PieceType subPT);
    void addSubSub(chess::Color stm, chess::Square add, chess::PieceType addPT, chess::Square sub1, chess::PieceType subPT1, chess::Square sub2, chess::PieceType subPT2);
    void addAddSubSub(
        chess::Color stm,
        chess::Square add1,
        chess::PieceType addPT1,
        chess::Square add2,
        chess::PieceType addPT2,
        chess::Square sub1,
        chess::PieceType subPT1,
        chess::Square sub2,
        chess::PieceType subPT2
    );

    bool operator==(const AccumulatorPair& other) const {
        return white == other.white && black == other.black;
    }
};