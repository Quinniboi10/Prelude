#pragma once

#include "types.h"

// ************ TUNING ************
// #define TUNE

// *********** HISTORIES ***********
constexpr i32 MAX_HISTORY   = 16384;
constexpr i32 MAX_CORRHIST  = 1024;
constexpr i32 CORRHIST_SIZE = 16384;

// ************ SEARCH ************
constexpr usize MAX_PLY   = 255;
constexpr i32 ONE_PLY     = 128;
constexpr i16 BENCH_DEPTH = 12;

struct PreludeConfig {
    bool tb_enabled           = false;
    i32 syzygy_depth          = 1;
    i32 syzygy_probe_limit    = 32;
    usize move_overhead       = 20;
    bool nodes_are_soft_nodes = false;
    bool use_analyst          = true;
    bool uci_enabled          = false;
};

inline PreludeConfig prelude_config;
