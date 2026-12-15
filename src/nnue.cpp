#include "nnue.h"
#include "config.h"
#include "../external/singularity/src/board.h"
#include "util.h"
#include "thread.h"
#include "accumulator.h"
#include "search.h"

#include "../external/fmt/fmt/format.h"

#include <cmath>
#include <iostream>
#include <string>
#include <fstream>
#include <cstring>
#include <algorithm>

using namespace chess;
using std::cerr;
using std::endl;
using std::cout;

i16 NNUE::relu(const i16 x) {
    if (x < 0)
        return 0;
    return x;
}

i16 NNUE::crelu(const i16 x) {
    if (x < 0)
        return 0;
    else if (x > QA)
        return QA;
    return x;
}

i32 NNUE::screlu(const i16 x) {
    if (x < 0)
        return 0;
    else if (x > QA)
        return QA * QA;
    return x * x;
}

#if defined(__x86_64__) || defined(__amd64__) || (defined(_WIN64) && (defined(_M_X64) || defined(_M_AMD64)) || defined(__ARM_NEON))
    #ifndef __ARM_NEON
        #include <immintrin.h>
    #endif
    #if defined(__AVX512F__)
        #pragma message("Using AVX512 NNUE inference")
using VectorI16 = __m512i;
using VectorI32 = __m512i;
        #define set1_epi16 _mm512_set1_epi16
        #define load_epi16(x) _mm512_load_si512(reinterpret_cast<const VectorI16*>(x))
        #define min_epi16 _mm512_min_epi16
        #define max_epi16 _mm512_max_epi16
        #define madd_epi16 _mm512_madd_epi16
        #define mullo_epi16 _mm512_mullo_epi16
        #define add_epi32 _mm512_add_epi32
        #define reduce_epi32 _mm512_reduce_add_epi32
    #elif defined(__AVX2__)
        #pragma message("Using AVX2 NNUE inference")
using VectorI16 = __m256i;
using VectorI32 = __m256i;
        #define set1_epi16 _mm256_set1_epi16
        #define load_epi16(x) _mm256_load_si256(reinterpret_cast<const VectorI16*>(x))
        #define min_epi16 _mm256_min_epi16
        #define max_epi16 _mm256_max_epi16
        #define madd_epi16 _mm256_madd_epi16
        #define mullo_epi16 _mm256_mullo_epi16
        #define add_epi32 _mm256_add_epi32
        #define reduce_epi32 \
            [](VectorI32 vec) { \
                __m128i xmm1 = _mm256_extracti128_si256(vec, 1); \
                __m128i xmm0 = _mm256_castsi256_si128(vec); \
                xmm0         = _mm_add_epi32(xmm0, xmm1); \
                xmm1         = _mm_shuffle_epi32(xmm0, 238); \
                xmm0         = _mm_add_epi32(xmm0, xmm1); \
                xmm1         = _mm_shuffle_epi32(xmm0, 85); \
                xmm0         = _mm_add_epi32(xmm0, xmm1); \
                return _mm_cvtsi128_si32(xmm0); \
            }
    #elif defined(__ARM_NEON)
        #include <arm_neon.h>
        #pragma message("Using NEON NNUE inference")
using VectorI16 = int16x8_t;
using VectorI32 = int32x4_t;
        #define set1_epi16 vdupq_n_s16
        #define load_epi16(x) vld1q_s16(reinterpret_cast<const i16*>(x))
        #define min_epi16 vminq_s16
        #define max_epi16 vmaxq_s16
        #define madd_epi16 \
            [](VectorI16 a, VectorI16 b) { \
                const VectorI16 low  = vmull_s16(vget_low_s16(a), vget_low_s16(b)); \
                const VectorI16 high = vmull_high_s16(a, b); \
                return vpaddq_s32(low, high); \
            }
        #define mullo_epi16 vmulq_s16
        #define add_epi32 vaddq_s32
        #define reduce_epi32 vaddvq_s32
    #else
        #pragma message("Using SSE NNUE inference")
// Assumes SSE support here
using VectorI16 = __m128i;
using VectorI32 = __m128i;
        #define set1_epi16 _mm_set1_epi16
        #define load_epi16(x) _mm_load_si128(reinterpret_cast<const VectorI16*>(x))
        #define min_epi16 _mm_min_epi16
        #define max_epi16 _mm_max_epi16
        #define madd_epi16 _mm_madd_epi16
        #define mullo_epi16 _mm_mullo_epi16
        #define add_epi32 _mm_add_epi32
        #define reduce_epi32 \
            [](VectorI32 vec) { \
                __m128i xmm1 = _mm_shuffle_epi32(vec, 238); \
                vec          = _mm_add_epi32(vec, xmm1); \
                xmm1         = _mm_shuffle_epi32(vec, 85); \
                vec          = _mm_add_epi32(vec, xmm1); \
                return _mm_cvtsi128_si32(vec); \
            }
    #endif
i32 NNUE::vectorized_screlu(const Accumulator& stm, const Accumulator& nstm, usize bucket) {
    const usize VECTOR_SIZE = sizeof(VectorI16) / sizeof(i16);
    static_assert(HL_SIZE % VECTOR_SIZE == 0, "HL size must be divisible by the native register size of your CPU for vectorization to work");
    const VectorI16 VEC_QA   = set1_epi16(QA);
    const VectorI16 VEC_ZERO = set1_epi16(0);

    VectorI32 accumulator{};

    #pragma unroll
    for (usize i = 0; i < HL_SIZE; i += VECTOR_SIZE) {
        // Load accumulators
        const VectorI16 stm_accum_values  = load_epi16(&stm[i]);
        const VectorI16 nstm_accum_values = load_epi16(&nstm[i]);

        // Clamp values
        const VectorI16 stm_clamped  = min_epi16(VEC_QA, max_epi16(stm_accum_values, VEC_ZERO));
        const VectorI16 nstm_clamped = min_epi16(VEC_QA, max_epi16(nstm_accum_values, VEC_ZERO));

        // Load weights
        const VectorI16 stm_weights  = load_epi16(reinterpret_cast<const VectorI16*>(&to_out_weights[bucket][i]));
        const VectorI16 nstm_weights = load_epi16(reinterpret_cast<const VectorI16*>(&to_out_weights[bucket][i + HL_SIZE]));

        // SCReLU it
        const VectorI32 stm_activated  = madd_epi16(stm_clamped, mullo_epi16(stm_clamped, stm_weights));
        const VectorI32 nstm_activated = madd_epi16(nstm_clamped, mullo_epi16(nstm_clamped, nstm_weights));

        accumulator = add_epi32(accumulator, stm_activated);
        accumulator = add_epi32(accumulator, nstm_activated);
    }

    return reduce_epi32(accumulator);
}
#else
    #pragma message("Using compiler optimized NNUE inference")
i32 NNUE::vectorized_screlu(const Accumulator& stm, const Accumulator& nstm, usize bucket) {
    i32 res = 0;

    #pragma unroll
    for (usize i = 0; i < HL_SIZE; i++) {
        res += (i32) screlu(stm[i]) * to_out_weights[bucket][i];
        res += (i32) screlu(nstm[i]) * to_out_weights[bucket][i + HL_SIZE];
    }
    return res;
}
#endif

// Finds the input feature
usize NNUE::feature(Color perspective, Color color, PieceType piece, Square square) {
    int color_index  = (perspective == color) ? 0 : 1;
    int square_index = (perspective == BLACK) ? square.sq ^ 0b111000 : square.sq;  // Flips the rank

    return color_index * 64 * 6 + piece * 64 + square_index;
}

void NNUE::load_network(const std::string& filepath) {
    std::ifstream stream(filepath, std::ios::binary);
    if (!stream.is_open()) {
        cerr << "Failed to open file: " + filepath << endl;
        cerr << "Expect engine to not work as intended with bad evaluation" << endl;
    }

    // Load to_hl_weights
    for (usize i = 0; i < to_hl_weights.size(); ++i) {
        to_hl_weights[i] = read_little_endian<i16>(stream);
    }

    // Load hl_bias
    for (usize i = 0; i < hl_bias.size(); ++i) {
        hl_bias[i] = read_little_endian<i16>(stream);
    }

    // Load to_out_weights
    for (usize i = 0; i < to_out_weights.size(); ++i) {
        for (usize j = 0; j < to_out_weights[i].size(); j++) {
            to_out_weights[i][j] = read_little_endian<i16>(stream);
        }
    }

    // Load output_bias
    for (usize i = 0; i < output_bias.size(); ++i) {
        output_bias[i] = read_little_endian<i16>(stream);
    }
}

// Returns the output of the NN
int NNUE::forward_pass(const Board* board, const AccumulatorPair& accumulators) {
    const usize divisor       = 32 / OUTPUT_BUCKETS;
    const usize output_bucket = (board->pieces().popcount() - 2) / divisor;

    const Accumulator& accumulator_stm = board->stm == WHITE ? accumulators.white : accumulators.black;
    const Accumulator& accumulator_opp = ~board->stm == WHITE ? accumulators.white : accumulators.black;

    // Accumulate output for STM and OPP using separate weight segments
    i64 eval = 0;

    if constexpr (ACTIVATION != ::SCRELU) {
        for (usize i = 0; i < HL_SIZE; i++) {
            // First HL_SIZE weights are for STM
            if constexpr (ACTIVATION == ::RELU)
                eval += relu(accumulator_stm[i]) * to_out_weights[output_bucket][i];
            if constexpr (ACTIVATION == ::CRELU)
                eval += crelu(accumulator_stm[i]) * to_out_weights[output_bucket][i];

            // Last HL_SIZE weights are for OPP
            if constexpr (ACTIVATION == ::RELU)
                eval += relu(accumulator_opp[i]) * to_out_weights[output_bucket][HL_SIZE + i];
            if constexpr (ACTIVATION == ::CRELU)
                eval += crelu(accumulator_opp[i]) * to_out_weights[output_bucket][HL_SIZE + i];
        }
    }
    else
        eval = vectorized_screlu(accumulator_stm, accumulator_opp, output_bucket);


    // Dequantization
    if constexpr (ACTIVATION == ::SCRELU)
        eval /= QA;

    eval += output_bias[output_bucket];

    // Apply output bias and scale the result
    return (eval * EVAL_SCALE) / (QA * QB);
}

// Debug feature based on SF
void NNUE::show_buckets(const Board* board, const AccumulatorPair& accumulators) {
    const usize divisor      = 32 / OUTPUT_BUCKETS;
    const usize using_bucket = (board->pieces().popcount() - 2) / divisor;

    int static_eval = 0;

    cout << "+------------+------------+" << endl;
    cout << "|   Bucket   | Evaluation |" << endl;
    cout << "+------------+------------+" << endl;

    const Accumulator& accumulator_stm = board->stm == WHITE ? accumulators.white : accumulators.black;
    const Accumulator& accumulator_opp = ~board->stm == WHITE ? accumulators.white : accumulators.black;

    for (usize output_bucket = 0; output_bucket < OUTPUT_BUCKETS; output_bucket++) {
        // Accumulate output for STM and OPP using separate weight segments
        i64 eval = 0;

        if constexpr (ACTIVATION != ::SCRELU) {
            for (usize i = 0; i < HL_SIZE; i++) {
                // First HL_SIZE weights are for STM
                if constexpr (ACTIVATION == ::RELU)
                    eval += relu(accumulator_stm[i]) * to_out_weights[output_bucket][i];
                if constexpr (ACTIVATION == ::CRELU)
                    eval += crelu(accumulator_stm[i]) * to_out_weights[output_bucket][i];

                // Last HL_SIZE weights are for OPP
                if constexpr (ACTIVATION == ::RELU)
                    eval += relu(accumulator_opp[i]) * to_out_weights[output_bucket][HL_SIZE + i];
                if constexpr (ACTIVATION == ::CRELU)
                    eval += crelu(accumulator_opp[i]) * to_out_weights[output_bucket][HL_SIZE + i];
            }
        }
        else
            eval = vectorized_screlu(accumulator_stm, accumulator_opp, output_bucket);


        // Dequantization
        if constexpr (ACTIVATION == ::SCRELU)
            eval /= QA;

        eval += output_bias[output_bucket];

        // Apply output bias and scale the result
        static_eval = (eval * EVAL_SCALE) / (QA * QB);

        cout << "| " << pad_str(std::to_string(output_bucket), 11, 0) << "|  " << (static_eval > 0 ? "+" : "-") << " " << pad_str(fmt::format("{:.2f}", std::abs(static_eval / 100.0)), 8, 0) << "|";
        if (output_bucket == using_bucket)
            cout << " <- Current bucket";
        cout << endl;
        if (output_bucket == OUTPUT_BUCKETS - 1)
            cout << "+------------+------------+" << endl;
    }
}

i16 NNUE::evaluate(const Board& board, search::ThreadInfo& this_thread) {
#ifndef NDEBUG
    AccumulatorPair verif_accumulator;
    verif_accumulator.reset_accumulators(board);
    if (verif_accumulator != this_thread.accumulator_stack.top())
        cout << board << endl;
    traced_assert(verif_accumulator == this_thread.accumulator_stack.top());
#endif
    return std::clamp(forward_pass(&board, this_thread.accumulator_stack.top()), static_cast<int>(search::TB_MATED_IN_MAX_PLY), static_cast<int>(search::TB_MATE_IN_MAX_PLY));
}