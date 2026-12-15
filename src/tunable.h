#pragma once

#include <iostream>
#include <string>
#include <vector>

#include "types.h"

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
    this->min   = min;
    this->max   = max;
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

    #define tunable(name, value, min, max) \
        inline IndividualOption name { \
            #name, value, min, max, (max - min) / 20 \
        }
#else
    #define tunable(name, value, min, max) constexpr i32 name = value
#endif

// Piece values
static i32 PAWN_VALUE = 100;
tunable(KNIGHT_VALUE, 316, 150, 600);
tunable(BISHOP_VALUE, 328, 150, 600);
tunable(ROOK_VALUE, 493, 250, 1000);
tunable(QUEEN_VALUE, 982, 500, 2000);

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
tunable(DEFAULT_HISTORY_VALUE, 5, -200, 200);
constexpr i32 MAX_HISTORY = 16384;

// Aspr windows
constexpr i32 MIN_ASP_WINDOW_DEPTH = 5;
tunable(INITIAL_ASP_WINDOW, 30, 10, 40);
tunable(ASP_WIDENING_FACTOR, 2591, 1536, 4096);  // Quantized by 1024

// Move ordering
tunable(MO_VICTIM_WEIGHT, 97, 10, 200);
tunable(MO_CAPTURE_SEE_THRESHOLD, -56, -200, 0);
tunable(MO_CAPTHIST_WEIGHT, 891, 128, 4096);
tunable(MO_HIST_WEIGHT, 996, 128, 4096);
tunable(MO_CONTHIST_1PLY_WEIGHT, 1075, 128, 4096);
tunable(MO_CONTHIST_2PLY_WEIGHT, 1067, 128, 4096);

// Main search heuristics
tunable(RFP_DEPTH_SCALAR, 66, 35, 120);

constexpr i32 RAZORING_DEPTH = 4;
tunable(RAZORING_DEPTH_SCALAR, 550, 300, 700);

constexpr int NMP_REDUCTION     = 3;
constexpr int NMP_DEPTH_DIVISOR = 3;
tunable(NMP_EVAL_DIVISOR, 159, 120, 200);

tunable(FUTILITY_PRUNING_MARGIN, 100, 75, 130);
tunable(FUTILITY_PRUNING_SCALAR, 78, 50, 120);

constexpr int SE_MIN_DEPTH = 8;
tunable(SE_DOUBLE_MARGIN, 30, 20, 40);

tunable(LMR_QUIET_CONST, 1456, 512, 2048);     // Quantized by 1024
tunable(LMR_NOISY_CONST, 202, 0, 512);         // Quantized by 1024
tunable(LMR_QUIET_DIVISOR, 2835, 1024, 4096);  // Quantized by 1024
tunable(LMR_NOISY_DIVISOR, 3319, 2048, 4096);  // Quantized by 1024
tunable(LMR_NONPV, 1046, 128, 2048);
tunable(LMR_TT_NOISY, 1024, 128, 2048);

constexpr int MIN_HIST_PRUNING_DEPTH = 5;
tunable(HIST_PRUNING_MARGIN, -499, -600, -200);
tunable(HIST_PRUNING_SCALAR, -2582, -3500, -1750);

tunable(HIST_BONUS_A, 21, 0, 40);
tunable(HIST_BONUS_B, 1, 0, 40);

tunable(SEE_NOISY_SCALAR, -77, -150, -40);
tunable(SEE_QUIET_SCALAR, -25, -12, -50);

// Qsearch heuristics
tunable(QS_FUTILITY_MARGIN, 104, 30, 150);

// Time management
tunable(DEFAULT_MOVES_TO_GO, 19018, 15360, 40960);  // Quantized by 1024
tunable(INC_DIVISOR, 2156, 512, 5120);              // Quantized by 1024