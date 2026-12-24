#pragma once

#include <array>
#include <string>
#include <memory>

#include "config.h"

#include "../external/singularity/src/multiarray.h"
#include "../external/singularity/src/numbers.h"
#include "../external/singularity/src/board.h"

#include "../external/MantaRay/MantaRay.h"

#ifdef __AVX512F__
constexpr usize ALIGNMENT = 64;
#else
constexpr usize ALIGNMENT = 32;
#endif


constexpr usize HL_SIZE        = 1024;
constexpr i16 EVAL_SCALE       = 160;
constexpr usize OUTPUT_BUCKETS = 8;

constexpr int RELU   = 0;
constexpr int CRELU  = 1;
constexpr int SCRELU = 2;

constexpr int ACTIVATION = SCRELU;

constexpr auto NNUE() {
    using namespace MantaRay;

    // Note: If QA/QB are changed, clipping will need to be changed accordingly
    constexpr auto QA = 255;
    constexpr auto QB = 64;

    auto [stm, nstm] = Input<KingBuckets<Mirrored({})>>();

    const auto l0 = Affine(768, HL_SIZE, Weights<i16>(QA, Clip(1.98)), Biases<i16>(QA, Clip(1.98)));

    const auto y0 = SquaredClippedReLU(l0(stm));
    const auto y1 = SquaredClippedReLU(l0(nstm));

    const auto out = Affine(2048, 8, Weights<i16>(64, Clip(1.98)).RowMajor(), Biases<i16>(QA * QB), DivideBy(QA));

    return Output(Select<MaterialCount<8>>(out(Concat(y0, y1))), EVAL_SCALE);
}

static_assert(
    chess::PAWN == static_cast<int>(MantaRay::Piece::Pawn) && chess::KNIGHT == static_cast<int>(MantaRay::Piece::Knight) && chess::BISHOP == static_cast<int>(MantaRay::Piece::Bishop)
    && chess::ROOK == static_cast<int>(MantaRay::Piece::Rook) && chess::QUEEN == static_cast<int>(MantaRay::Piece::Queen) && chess::KING == static_cast<int>(MantaRay::Piece::King)
);

using AccumulatorStack = MantaRay::AccumulatorStack<NNUE, MAX_PLY + 1>;

inline auto nnue = std::make_unique<MantaRay::Network<NNUE>>();
