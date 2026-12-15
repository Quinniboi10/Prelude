#pragma once

#include <array>

#include "types.h"
#include "config.h"
#include "../external/singularity/src/move.h"

using Accumulator = std::array<i16, HL_SIZE>;

struct AccumulatorPair {
    alignas(32) Accumulator white;
    alignas(32) Accumulator black;

    void reset_accumulators(const chess::Board& board);

    void update(const chess::Board& board, const chess::Move m, const chess::PieceType to_pt);

    void add_sub(chess::Color stm, chess::Square add, chess::PieceType add_pt, chess::Square sub, chess::PieceType sub_pt);
    void add_sub_sub(chess::Color stm, chess::Square add, chess::PieceType add_pt, chess::Square sub1, chess::PieceType sub_pt1, chess::Square sub2, chess::PieceType sub_pt2);
    void add_add_sub_sub(
        chess::Color stm,
        chess::Square add1,
        chess::PieceType add_pt1,
        chess::Square add2,
        chess::PieceType add_pt2,
        chess::Square sub1,
        chess::PieceType sub_pt1,
        chess::Square sub2,
        chess::PieceType sub_pt2
    );

    bool operator==(const AccumulatorPair& other) const {
        return white == other.white && black == other.black;
    }
};