#pragma once

#include "types.h"

// ************ TUNING ************
// #define TUNE

// ************ SEARCH ************
constexpr usize MAX_PLY   = 255;
constexpr i16 BENCH_DEPTH = 12;

inline usize move_overhead = 20;
