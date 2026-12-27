#pragma once

#include <array>
#include <string>
#include <memory>

#include "config.h"

#include "../external/singularity/src/multiarray.h"
#include "../external/singularity/src/numbers.h"
#include "../external/singularity/src/board.h"

#include "../external/MantaRay/MantaRay.h"

constexpr usize HL_SIZE        = 1024;
constexpr i16 EVAL_SCALE       = 160;
constexpr usize OUTPUT_BUCKETS = 8;

constexpr auto NNUE() {
    using namespace MantaRay;

    // Note: If QA/QB are changed, clipping will need to be changed accordingly
    constexpr auto QA = 255;
    constexpr auto QB = 64;

    auto [stm, nstm] = Input<KingBuckets<Mirrored({})>>();

    const auto l0 = Affine(768, HL_SIZE, Weights<i16>(QA, Clip(1.98)), Biases<i16>(QA, Clip(1.98)));

    const auto y0 = SquaredClippedReLU(l0(stm));
    const auto y1 = SquaredClippedReLU(l0(nstm));

    const auto out = Affine(2 * HL_SIZE, OUTPUT_BUCKETS, Weights<i16>(64, Clip(1.98)).RowMajor(), Biases<i16>(QA * QB), DivideBy(QA));

    return Output(Select<MaterialCount<OUTPUT_BUCKETS>>(out(Concat(y0, y1))), EVAL_SCALE);
}

static_assert(
    chess::PAWN == static_cast<int>(MantaRay::Piece::Pawn) && chess::KNIGHT == static_cast<int>(MantaRay::Piece::Knight) && chess::BISHOP == static_cast<int>(MantaRay::Piece::Bishop)
    && chess::ROOK == static_cast<int>(MantaRay::Piece::Rook) && chess::QUEEN == static_cast<int>(MantaRay::Piece::Queen) && chess::KING == static_cast<int>(MantaRay::Piece::King)
);

using AccumulatorStack = MantaRay::AccumulatorStack<NNUE, MAX_PLY + 1>;

inline auto nnue = std::make_unique<MantaRay::Network<NNUE>>();

struct MantaRayAdapter {
    const chess::Board& board;

    explicit MantaRayAdapter(const chess::Board& b) :
        board(b) {
    }
    u64 Pieces(u8 side, MantaRay::Piece piece) const {
        using namespace chess;
        const Color c      = side == MantaRay::White ? WHITE : BLACK;
        const PieceType pt = static_cast<PieceType>(piece);
        return this->board.pieces(c, pt).as_u64();
    }
    u64 Occupied() const {
        return this->board.pieces().as_u64();
    }
    u8 King(u8 side) const {
        using namespace chess;
        const Color c = side == MantaRay::White ? WHITE : BLACK;
        return this->board.pieces(c, KING).get_lsb().sq;
    }
    u8 At(u8 square) const {
        using namespace chess;
        const Square sq    = Square(square);
        const Color c      = board.read_sq_color(sq);
        const PieceType pt = board.read_sq(sq);

        const u8 manta_c = c == WHITE ? MantaRay::White : MantaRay::Black;
        if (pt == NO_PIECE_TYPE)
            return 12;
        return manta_c * 6 + pt;
    }
    u8 SideToMove() const {
        using namespace chess;
        return this->board.stm == WHITE ? MantaRay::White : MantaRay::Black;
    }
};
