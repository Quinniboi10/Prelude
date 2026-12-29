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
tunable(KNIGHT_VALUE, 308);
tunable(BISHOP_VALUE, 314);
tunable(ROOK_VALUE, 499);
tunable(QUEEN_VALUE, 961);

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
tunable(PAWN_CORRHIST_WEIGHT, 63);

// Aspiration windows
tunable(MIN_ASP_WINDOW_DEPTH, 653);
tunable(INITIAL_ASP_WINDOW, 30);
tunable(ASP_WIDENING_FACTOR, 2361);  // Quantized by 1024

// Move ordering
tunable(MO_VICTIM_WEIGHT, 97);
tunable(MO_CAPTURE_SEE_THRESHOLD, 55);
tunable(MO_CAPTHIST_WEIGHT, 865);
tunable(MO_HIST_WEIGHT, 894);
tunable(MO_CONTHIST_1PLY_WEIGHT, 1077);
tunable(MO_CONTHIST_2PLY_WEIGHT, 1061);

// Main search heuristics
tunable(IIR_MIN_DEPTH, 574);
tunable(IIR_REDUCTION, 128);
tunable(OPP_BETTER_MIN_REDUCTION, 410);
tunable(OPP_BETTER_UNREDUCTION, 133);

tunable(RFP_MAX_DEPTH, 914);
tunable(RFP_DEPTH_SCALAR, 64);

tunable(RAZORING_DEPTH, 478);
tunable(RAZORING_DEPTH_SCALAR, 609);

tunable(NMP_REDUCTION, 434);
tunable(NMP_DEPTH_DIVISOR, 361);
tunable(NMP_VERIFICATION_DEPTH, 2026);
tunable(NMP_EVAL_DIVISOR, 163);

tunable(FUTILITY_PRUNING_DEPTH, 765);
tunable(FUTILITY_PRUNING_MARGIN, 106);
tunable(FUTILITY_PRUNING_SCALAR, 84);

tunable(SE_MIN_DEPTH, 909);
tunable(SE_MIN_TT_DEPTH_DIFFERENCE, 385);
tunable(SE_BETA_DEPTH_SCALAR, 70);
tunable(SE_DOUBLE_MARGIN, 31);
tunable(SE_EXTENSION, 130);
tunable(SE_DOUBLE_EXTENSION, 279);
tunable(NEGEXT_REDUCTION, 250);

tunable(LMR_MIN_DEPTH, 243);
// LMR coefficients retain their original 1024 scale.
tunable(LMR_QUIET_CONST, 1563);
tunable(LMR_NOISY_CONST, 195);
tunable(LMR_QUIET_DIVISOR, 2957);
tunable(LMR_NOISY_DIVISOR, 3119);  // Quantized by 1024
tunable(LMR_NONPV, 1041);
tunable(LMR_TT_NOISY, 985);
tunable(LMR_TT_WAS_PV, 1152);
tunable(LMR_GIVES_CHECK, 804);
tunable(LMR_NOT_IMPROVING, 930);
tunable(LMR_OPP_WORSENING, 857);

tunable(MIN_HIST_PRUNING_DEPTH, 638);
tunable(HIST_PRUNING_MARGIN, 523);
tunable(HIST_PRUNING_SCALAR, 2753);

tunable(HIST_BONUS_A, 22);
tunable(HIST_BONUS_B, 1);

tunable(SEE_PRUNING_DEPTH_SCALAR, 79);

// Qsearch heuristics
tunable(QS_FUTILITY_MARGIN, 106);

// Time management
tunable(DEFAULT_MOVES_TO_GO, 18081);  // Quantized by 1024
tunable(INC_DIVISOR, 1938);           // Quantized by 1024

finetunable(SOFT_TIME_FAC, 590, 0.5);  // Quantized by 1024

tunable(TT_MIN_REPLACEMENT_DEPTH_DIFF, 513);
