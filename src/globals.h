#pragma once

#include "nnue.h"

extern bool tb_enabled;
extern i32 syzygy_depth;
extern i32 syzygy_probe_limit;
extern NNUE nnue;

extern MultiArray<u64, 64, 64> LINE;
extern MultiArray<u64, 64, 64> LINESEG;