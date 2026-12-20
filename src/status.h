#pragma once

#include "pvlist.h"

struct PreludeStatus {
    PVList pv;
    u64 time_ms;
    u64 tb_hits;
    u64 nodes;
    u64 nps;
    usize depth;
    usize seldepth;
    usize hashfull;
    i32 score;

    bool searching;
};