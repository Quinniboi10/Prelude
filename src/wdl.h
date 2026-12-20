#pragma once

#include "../external/singularity/src/board.h"

struct WinRateParams {
    double a;
    double b;
};

// From SF
WinRateParams win_rate_params(const chess::Board& board);

// The win rate model is 1 / (1 + exp((a - eval) / b)), where a = p_a(material) and b = p_b(material).
// It fits the LTC fishtest statistics rather accurately.
int win_rate_model(int v, const chess::Board& board);

int scale_eval(int eval, const chess::Board& board);

std::tuple<i16, i16, i16> get_wdl(const chess::Board& board, const i16 score);