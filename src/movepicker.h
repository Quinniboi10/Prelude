#pragma once

#include <array>
#include <utility>

#include "tunable.h"
#include "types.h"
#include "thread.h"
#include "ttable.h"
#include "search.h"
#include "see.h"

#include "../external/singularity/src/move.h"
#include "../external/singularity/src/board.h"
#include "../external/singularity/src/movegen.h"

int evaluate(chess::Board& board, search::ThreadInfo& this_thread, search::SearchStack* ss, chess::Move m) {
    auto evaluate_mvvlva = [&]() {
        int victim   = piece_value(board.read_sq(m.to()));
        int attacker = piece_value(board.read_sq(m.from()));

        return (victim * MO_VICTIM_WEIGHT) - attacker;
    };
    if (board.is_capture(m))
        return evaluate_mvvlva() + 600'000 - 800'000 * !see(board, m, -MO_CAPTURE_SEE_THRESHOLD) + this_thread.get_capthist(board, m) * (static_cast<double>(MO_CAPTHIST_WEIGHT) / 1024);

    int res = this_thread.get_hist(board.stm, m) * (static_cast<double>(MO_HIST_WEIGHT) / 1024);
    if (ss != nullptr && (ss - 1)->conthist != nullptr)
        res += this_thread.get_conthist((ss - 1)->conthist, board, m) * (static_cast<double>(MO_CONTHIST_1PLY_WEIGHT) / 1024);
    if (ss != nullptr && (ss - 2)->conthist != nullptr)
        res += this_thread.get_conthist((ss - 2)->conthist, board, m) * (static_cast<double>(MO_CONTHIST_2PLY_WEIGHT) / 1024);
    return res;
}

template<chess::movegen::Mode mode>
struct MovePicker {
    chess::MoveList moves;
    std::array<int, 256> move_scores;
    u16 seen;
    chess::Move tt_move;

    MovePicker(chess::Board& board, search::ThreadInfo& this_thread, Transposition* tt_entry, search::SearchStack* ss = nullptr) {
        moves = chess::movegen::generate_moves(board, mode);
        seen  = 0;

        const bool tt_hit = tt_entry->hash() == board.hash;
        tt_move = tt_hit ? tt_entry->move() : chess::Move::null();

        for (usize i = 0; i < moves.size(); i++) {
            const chess::Move m = moves.begin()[i];

            move_scores[i] = evaluate(board, this_thread, ss, m);
            move_scores[i] += 700'000 * (m == tt_move);
        }
    }

    [[nodiscard]] u16 find_next() {
        u16 best       = seen;
        int best_score = move_scores[seen];

        for (u16 i = seen; i < moves.size(); i++) {
            if (move_scores[i] > best_score) {
                best       = i;
                best_score = move_scores[i];
            }
        }

        if (best != seen) {
            std::swap(moves.begin()[seen], moves.begin()[best]);
            std::swap(move_scores[seen], move_scores[best]);
        }

        return seen++;
    }


    bool has_next() {
        return seen < moves.size();
    }
    chess::Move get_next() {
        traced_assert(has_next());
        return moves.begin()[find_next()];
    }
};