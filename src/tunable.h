#pragma once

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

#include "types.h"
#include "config.h"

#include "../external/singularity/src/board.h"

#ifdef TUNE
struct IndividualOption {
    std::string name;
    i32 value;
    i32 min;
    i32 max;
    i32 step;

    IndividualOption(std::string name, i32 value, i32 min, i32 max, i32 step);

    void set_value(i32 value) {
        this->value = value;
    }

    operator i32() const {
        return value;
    }
};

inline std::vector<IndividualOption*> tunables;

inline IndividualOption::IndividualOption(std::string name, i32 value, i32 min, i32 max, i32 step) {
    this->name  = name;
    this->value = value;
    this->min   = std::max<i32>(0, min);
    this->max   = std::max<i32>(5, max);
    this->step  = step;

    tunables.push_back(this);
}

static void set_tunable(std::string name, i32 value) {
    for (auto tunable : tunables) {
        if (tunable->name == name) {
            tunable->value = value;
            break;
        }
    }
}

static void print_tune_uci() {
    for (auto tunable : tunables)
        std::cout << "option name " << tunable->name << " type spin default " << tunable->value << " min " << tunable->min << " max " << tunable->max << std::endl;
}

static void print_tune_ob() {
    for (auto tunable : tunables)
        std::cout << tunable->name << ", int, " << tunable->value << ", " << tunable->min << ", " << tunable->max << ", " << tunable->step << ", 0.002" << std::endl;
}

    #define tunable(name, value) \
        inline auto name = IndividualOption( \
            #name, value, value / 2, value * 2, (2 * value - value / 2) / 20 \
        )
    #define finetunable(name, value, step_mult) \
        inline auto name = IndividualOption( \
            #name, value, value / 2, value * 2, (2 * value - value / 2) * step_mult / 20 \
        )
#else
    #define tunable(name, value) constexpr i32 name = value
    #define finetunable(name, value, step_mult) constexpr i32 name = value
#endif

// Piece values
static i32 PAWN_VALUE = 100;
tunable(KNIGHT_VALUE, 316);
tunable(BISHOP_VALUE, 328);
tunable(ROOK_VALUE, 493);
tunable(QUEEN_VALUE, 982);

inline i32 piece_value(chess::PieceType pt) {
    switch (pt) {
        case chess::PAWN:
            return PAWN_VALUE;
        case chess::KNIGHT:
            return KNIGHT_VALUE;
        case chess::BISHOP:
            return BISHOP_VALUE;
        case chess::ROOK:
            return ROOK_VALUE;
        case chess::QUEEN:
            return QUEEN_VALUE;
        default:
            return 0;
    }
}

// Histories
tunable(DEFAULT_HISTORY_VALUE, 5);
tunable(PAWN_CORRHIST_WEIGHT, 66);

// Aspiration windows
tunable(MIN_ASP_WINDOW_DEPTH, 5 * ONE_PLY);
tunable(INITIAL_ASP_WINDOW, 30);
tunable(ASP_WIDENING_FACTOR, 2591);  // Quantized by 1024

// Move ordering
tunable(MO_VICTIM_WEIGHT, 97);
tunable(MO_CAPTURE_SEE_THRESHOLD, 56);
tunable(MO_CAPTHIST_WEIGHT, 891);
tunable(MO_HIST_WEIGHT, 996);
tunable(MO_CONTHIST_1PLY_WEIGHT, 1075);
tunable(MO_CONTHIST_2PLY_WEIGHT, 1067);

// Main search heuristics
tunable(IIR_MIN_DEPTH, 5 * ONE_PLY);
tunable(IIR_REDUCTION, ONE_PLY);
tunable(OPP_BETTER_MIN_REDUCTION, 3 * ONE_PLY);
tunable(OPP_BETTER_UNREDUCTION, ONE_PLY);

tunable(RFP_MAX_DEPTH, 7 * ONE_PLY);
tunable(RFP_DEPTH_SCALAR, 66);

tunable(RAZORING_DEPTH, 4 * ONE_PLY);
tunable(RAZORING_DEPTH_SCALAR, 550);

tunable(NMP_REDUCTION, 3 * ONE_PLY);
tunable(NMP_DEPTH_DIVISOR, 3 * ONE_PLY);
tunable(NMP_VERIFICATION_DEPTH, 14 * ONE_PLY);
tunable(NMP_EVAL_DIVISOR, 159);

tunable(FUTILITY_PRUNING_DEPTH, 6 * ONE_PLY);
tunable(FUTILITY_PRUNING_MARGIN, 100);
tunable(FUTILITY_PRUNING_SCALAR, 78);

tunable(SE_MIN_DEPTH, 8 * ONE_PLY);
tunable(SE_MIN_TT_DEPTH_DIFFERENCE, 3 * ONE_PLY);
tunable(SE_BETA_DEPTH_SCALAR, ONE_PLY / 2);
tunable(SE_DOUBLE_MARGIN, 30);
tunable(SE_EXTENSION, ONE_PLY);
tunable(SE_DOUBLE_EXTENSION, 2 * ONE_PLY);
tunable(NEGEXT_REDUCTION, 2 * ONE_PLY);

tunable(LMR_MIN_DEPTH, 2 * ONE_PLY);
// LMR coefficients retain their original 1024 scale.
tunable(LMR_QUIET_CONST, 1456);
tunable(LMR_NOISY_CONST, 202);
tunable(LMR_QUIET_DIVISOR, 2835);
tunable(LMR_NOISY_DIVISOR, 3319);  // Quantized by 1024
tunable(LMR_NONPV, 1046);
tunable(LMR_TT_NOISY, 1024);
tunable(LMR_TT_WAS_PV, 1200);
tunable(LMR_GIVES_CHECK, 800);
tunable(LMR_NOT_IMPROVING, 900);
tunable(LMR_OPP_WORSENING, 900);

tunable(MIN_HIST_PRUNING_DEPTH, 5 * ONE_PLY);
tunable(HIST_PRUNING_MARGIN, 499);
tunable(HIST_PRUNING_SCALAR, 2582);

tunable(HIST_BONUS_A, 21);
tunable(HIST_BONUS_B, 1);

tunable(SEE_PRUNING_DEPTH_SCALAR, 77);

// Qsearch heuristics
tunable(QS_FUTILITY_MARGIN, 104);

// Time management
tunable(DEFAULT_MOVES_TO_GO, 19018);  // Quantized by 1024
tunable(INC_DIVISOR, 2156);           // Quantized by 1024

finetunable(SOFT_TIME_FAC, 0.6 * 1024, 0.5);  // Quantized by 1024

tunable(TT_MIN_REPLACEMENT_DEPTH_DIFF, 4 * ONE_PLY);
