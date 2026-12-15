#pragma once

#include "types.h"

// ************ TUNING ************
// #define TUNE

// ************ SEARCH ************
constexpr usize MAX_PLY   = 255;
constexpr i16 BENCH_DEPTH = 12;

inline usize move_overhead = 20;

// ************ NNUE ************
constexpr i16 QA               = 255;
constexpr i16 QB               = 64;
constexpr i16 EVAL_SCALE       = 400;
constexpr usize HL_SIZE        = 1024;
constexpr usize OUTPUT_BUCKETS = 8;

constexpr int RELU   = 0;
constexpr int CRELU  = 1;
constexpr int SCRELU = 2;

constexpr int ACTIVATION = SCRELU;