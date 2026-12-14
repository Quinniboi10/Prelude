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

int evaluate(chess::Board& board, search::ThreadInfo& thisThread, search::SearchStack* ss, chess::Move m) {
    auto evaluateMVVLVA = [&]() {
        int victim   = piece_value(board.read_sq(m.to()));
        int attacker = piece_value(board.read_sq(m.from()));

        return (victim * MO_VICTIM_WEIGHT) - attacker;
    };
    if (board.is_capture(m))
        return evaluateMVVLVA() + 600'000 - 800'000 * !see(board, m, MO_CAPTURE_SEE_THRESHOLD) + thisThread.getCapthist(board, m) * (static_cast<double>(MO_CAPTHIST_WEIGHT) / 1024);

    int res = thisThread.getHist(board.stm, m) * (static_cast<double>(MO_HIST_WEIGHT) / 1024);
    if (ss != nullptr && (ss - 1)->conthist != nullptr)
        res += thisThread.getConthist((ss - 1)->conthist, board, m) * (static_cast<double>(MO_CONTHIST_1PLY_WEIGHT) / 1024);
    if (ss != nullptr && (ss - 2)->conthist != nullptr)
        res += thisThread.getConthist((ss - 2)->conthist, board, m) * (static_cast<double>(MO_CONTHIST_2PLY_WEIGHT) / 1024);
    return res;
}

template<chess::movegen::Mode mode>
struct Movepicker {
    chess::MoveList moves;
    std::array<int, 256> moveScores;
    u16 seen;
    chess::Move TTMove;

    Movepicker(chess::Board& board, search::ThreadInfo& thisThread, search::SearchStack* ss = nullptr) {
        moves = chess::movegen::generate_moves(board, mode);
        seen  = 0;

        TTMove = thisThread.TT.getEntry(board.hash)->move;

        for (usize i = 0; i < moves.size(); i++) {
            const chess::Move m = moves.begin()[i];

            moveScores[i] = evaluate(board, thisThread, ss, m);
            moveScores[i] += 700'000 * (m == TTMove);
        }
    }

    [[nodiscard]] u16 findNext() {
        u16 best      = seen;
        int bestScore = moveScores[seen];

        for (u16 i = seen; i < moves.size(); i++) {
            if (moveScores[i] > bestScore) {
                best      = i;
                bestScore = moveScores[i];
            }
        }

        if (best != seen) {
            std::swap(moves.begin()[seen], moves.begin()[best]);
            std::swap(moveScores[seen], moveScores[best]);
        }

        return seen++;
    }


    bool hasNext() {
        return seen < moves.size();
    }
    chess::Move getNext() {
        traced_assert(hasNext());
        return moves.begin()[findNext()];
    }
};