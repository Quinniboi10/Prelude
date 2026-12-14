#pragma once

#include <array>
#include <string>

#include "config.h"
#include "thread.h"
#include "accumulator.h"

#include "../external/singularity/src/multiarray.h"
#include "../external/singularity/src/numbers.h"

#ifdef __AVX512F__
constexpr usize ALIGNMENT = 64;
#else
constexpr usize ALIGNMENT = 32;
#endif

struct NNUE {
    alignas(ALIGNMENT) std::array<i16, HL_SIZE * 768> to_hl_weights;
    alignas(ALIGNMENT) std::array<i16, HL_SIZE> hl_bias;
    alignas(ALIGNMENT) MultiArray<i16, OUTPUT_BUCKETS, HL_SIZE * 2> weightsToOut;
    std::array<i16, OUTPUT_BUCKETS> outputBias;

    static i16 ReLU(const i16 x);
    static i16 CReLU(const i16 x);
    static i32 SCReLU(const i16 x);

    i32 vectorizedSCReLU(const Accumulator& stm, const Accumulator& nstm, usize bucket);

    static usize feature(chess::Color perspective, chess::Color color, chess::PieceType piece, chess::Square square);

    void loadNetwork(const std::string& filepath);

    int forwardPass(const chess::Board* board, const AccumulatorPair& accumulators);
    void showBuckets(const chess::Board* board, const AccumulatorPair& accumulators);

    i16 evaluate(const chess::Board& board, search::ThreadInfo& thisThread);
};