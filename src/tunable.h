#pragma once

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>
#include <cmath>

#include "types.h"
#include "config.h"

#include "../external/singularity/src/board.h"

#ifdef TUNE
struct Tunable {
    std::string name;
    i32 value;
    i32 min;
    i32 max;
    i32 step;

    Tunable(const std::string& name, i32 value, i32 min, i32 max, i32 step);

    void set_value(i32 value) {
        this->value = value;
    }
};

inline std::vector<Tunable*> tunables;

inline Tunable::Tunable(const std::string& name, i32 value, i32 min, i32 max, i32 step) {
    this->name  = name;
    this->value = value;
    this->min   = std::max<i32>(0, min);
    this->max   = std::max<i32>(5, max);
    this->step  = step;

    tunables.push_back(this);
}

static void set_tunable(const std::string& name, i32 value) {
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

struct IntTunable : Tunable {
    private:
    IntTunable(const std::string& name, i32 value, i32 min, i32 max, i32 step) : Tunable(name, value, min, max, step) {}
    public:
    
    static IntTunable build(const std::string& name, const i32 value) {
        const i32 min = value / 2;
        const i32 max = value * 2;
        return IntTunable(name, value, min, max, (max - min) / 20);
    }
    
    operator i32() const {
        return value;
    }
};

struct FloatTunable : Tunable {
    private:
    FloatTunable(const std::string& name, i32 value, i32 min, i32 max, i32 step) : Tunable(name, value, min, max, step) {}
    public:

    static FloatTunable build(const std::string& name, float value) {
        value *= 1000.0;
        const float min = value / 2;
        const float max = value * 2;
        return FloatTunable(name, value, min, max, (max - min) / 20);
    }

    operator float() const {
        return value / 1000.0;
    }
};


    #define itunable(name, value) \
        constexpr i32 name##_INIT = value; inline auto name = IntTunable::build(#name, value)
    #define ftunable(name, value) \
        constexpr float name##_INIT = value; inline auto name = FloatTunable::build(#name, value)
#else
    #define itunable(name, value) constexpr i32 name = value
    #define ftunable(name, value) constexpr float name = value
#endif

// Piece values
static i32 PAWN_VALUE = 100;
itunable(KNIGHT_VALUE, 316);
itunable(BISHOP_VALUE, 328);
itunable(ROOK_VALUE, 493);
itunable(QUEEN_VALUE, 982);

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
itunable(DEFAULT_HISTORY_VALUE, 5);
itunable(PAWN_CORRHIST_WEIGHT, 66);

// Aspiration windows
ftunable(MIN_ASP_WINDOW_DEPTH, 5);
itunable(INITIAL_ASP_WINDOW, 30);
itunable(ASP_WIDENING_FACTOR, 2591);  // Quantized by 1024

// Move ordering
itunable(MO_VICTIM_WEIGHT, 97);
itunable(MO_CAPTURE_SEE_THRESHOLD, 56);
itunable(MO_CAPTHIST_WEIGHT, 891);
itunable(MO_HIST_WEIGHT, 996);
itunable(MO_CONTHIST_1PLY_WEIGHT, 1075);
itunable(MO_CONTHIST_2PLY_WEIGHT, 1067);

// Main search heuristics
ftunable(IIR_MIN_DEPTH, 5);
ftunable(IIR_REDUCTION, 1);
ftunable(OPP_BETTER_MIN_REDUCTION, 3);
ftunable(OPP_BETTER_UNREDUCTION, 1);

ftunable(RFP_MAX_DEPTH, 7);
itunable(RFP_DEPTH_SCALAR, 66);

ftunable(RAZORING_DEPTH, 4);
itunable(RAZORING_DEPTH_SCALAR, 550);

ftunable(NMP_REDUCTION, 3);
ftunable(NMP_DEPTH_DIVISOR, 3);
ftunable(NMP_VERIFICATION_DEPTH, 14);
itunable(NMP_EVAL_DIVISOR, 159);

ftunable(FUTILITY_PRUNING_DEPTH, 6);
itunable(FUTILITY_PRUNING_MARGIN, 100);
itunable(FUTILITY_PRUNING_SCALAR, 78);

ftunable(SE_MIN_DEPTH, 8);
ftunable(SE_MIN_TT_DEPTH_DIFFERENCE, 3);
ftunable(SE_BETA_DEPTH_SCALAR, 0.5);
itunable(SE_DOUBLE_MARGIN, 30);
ftunable(SE_EXTENSION, 1);
ftunable(SE_DOUBLE_EXTENSION, 2);
ftunable(NEGEXT_REDUCTION, 2);

ftunable(LMR_MIN_DEPTH, 2);
// LMR coefficients retain their original 1024 scale.
itunable(LMR_QUIET_CONST, 1456);
itunable(LMR_NOISY_CONST, 202);
itunable(LMR_QUIET_DIVISOR, 2835);
itunable(LMR_NOISY_DIVISOR, 3319);  // Quantized by 1024
itunable(LMR_NONPV, 1046);
itunable(LMR_TT_NOISY, 1024);

ftunable(MIN_HIST_PRUNING_DEPTH, 5);
itunable(HIST_PRUNING_MARGIN, 499);
itunable(HIST_PRUNING_SCALAR, 2582);

ftunable(HIST_BONUS_A, 21);
ftunable(HIST_BONUS_B, 1);

itunable(SEE_PRUNING_DEPTH_SCALAR, 77);

// Qsearch heuristics
itunable(QS_FUTILITY_MARGIN, 104);

// Time management
itunable(DEFAULT_MOVES_TO_GO, 19018);  // Quantized by 1024
itunable(INC_DIVISOR, 2156);           // Quantized by 1024

itunable(TT_MIN_REPLACEMENT_DEPTH_DIFF, 512);  // Fractional units 
