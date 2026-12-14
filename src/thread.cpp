#include "thread.h"

#include "search.h"
#include "util.h"
#include "tunable.h"
#include "constants.h"

#include "../external/singularity/src/movegen.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <tuple>
#include <utility>

using namespace chess;

using namespace search;

ThreadInfo::ThreadInfo(ThreadType type, TranspositionTable& TT, std::atomic<bool>& breakFlag) :
    type(type),
    TT(TT),
    breakFlag(breakFlag) {
    deepFill(history, DEFAULT_HISTORY_VALUE);
    deepFill(conthist, DEFAULT_HISTORY_VALUE);
    deepFill(capthist, DEFAULT_HISTORY_VALUE);
    breakFlag.store(false, std::memory_order_relaxed);

    nodes        = 0;
    tbHits       = 0;
    seldepth     = 0;
    minRootScore = -MATE_SCORE;
    maxRootScore = MATE_SCORE;
    minNmpPly    = 0;
}
ThreadInfo::ThreadInfo(const ThreadInfo& other) :
    history(other.history),
    conthist(other.conthist),
    accumulatorStack(other.accumulatorStack),
    presearchHashHistory(other.presearchHashHistory),
    hashHistory(other.hashHistory),
    type(other.type),
    TT(other.TT),
    breakFlag(other.breakFlag),
    seldepth(other.seldepth),
    minRootScore(other.minRootScore),
    maxRootScore(other.maxRootScore),
    rootMoves(other.rootMoves),
    minNmpPly(other.minNmpPly) {
    nodes.store(other.nodes.load(std::memory_order_relaxed), std::memory_order_relaxed);
    tbHits.store(other.tbHits.load(std::memory_order_relaxed), std::memory_order_relaxed);
}

i64 ThreadInfo::getQuietHistory(Board& b, SearchStack* ss, Move m) const {
    i64 res = getHist(b.stm, m);
    if (ss != nullptr && (ss - 1)->conthist != nullptr)
        res += getConthist((ss - 1)->conthist, b, m);
    if (ss != nullptr && (ss - 2)->conthist != nullptr)
        res += getConthist((ss - 2)->conthist, b, m);

    return res;
}

void ThreadInfo::updateConthist(SearchStack* ss, Board& b, Move m, int bonus) {
    traced_assert(ss != nullptr);

    auto updateEntry = [&](int& entry) {
        int clampedBonus = std::clamp<i32>(bonus, -MAX_HISTORY, MAX_HISTORY);
        entry += clampedBonus - entry * std::abs(clampedBonus) / MAX_HISTORY;
    };

    if ((ss - 1)->conthist != nullptr)
        updateEntry((*(ss - 1)->conthist)[b.stm][b.read_sq(m.from())][m.to().sq]);

    if ((ss - 2)->conthist != nullptr)
        updateEntry((*(ss - 2)->conthist)[b.stm][b.read_sq(m.from())][m.to().sq]);
}

Board ThreadInfo::makePresearchMove(const Board& board, Move m) {
    presearchHashHistory.push_back(board.hash);

    return board.move(m);
}

std::pair<Board, ThreadStackManager> ThreadInfo::makeMove(const Board& board, Move m, SearchStack* ss) {
    Board new_board    = board.move(m);
    (ss + 1)->fromNull = false;

    accumulatorStack.push(accumulatorStack.top());
    accumulatorStack.topAsReference().update(new_board, m, board.read_sq(m.to()));

    return {std::piecewise_construct, std::forward_as_tuple(std::move(new_board)), std::forward_as_tuple(*this)};
}

bool ThreadInfo::canNullMove(const chess::Board& board, const SearchStack* ss) const {
    return !ss->fromNull && (board.pieces(board.stm).popcount() - board.pieces(board.stm, PAWN).popcount() > 1);
}

std::pair<Board, ThreadStackManager> ThreadInfo::makeNullMove(const Board& board, SearchStack* ss) {
    Board new_board    = board.null_move();
    (ss + 1)->fromNull = true;

    accumulatorStack.push(accumulatorStack.top());

    return {std::piecewise_construct, std::forward_as_tuple(std::move(new_board)), std::forward_as_tuple(*this)};
}

bool ThreadInfo::isDraw(chess::Board& b, usize ply) {
    // 50 move rule
    if (b.halfmove_clock >= 100)
        return movegen::generate_moves(b, movegen::ALL_MOVES).size() != 0;

    // Insufficient material
    if (b.pieces(PAWN).as_u64() == 0                                             // No pawns
        && b.pieces(QUEEN).as_u64() == 0                                         // No queens
        && b.pieces(ROOK).as_u64() == 0                                          // No rooks
        && ((b.pieces(BISHOP).as_u64() & LIGHT_SQ_BB) == 0                       // No light sq bishops
            || (b.pieces(BISHOP).as_u64() & DARK_SQ_BB) == 0)                    // OR no dark sq bishops
        && ((b.pieces(BISHOP).as_u64() == 0 || b.pieces(KNIGHT).as_u64()) == 0)  // Not bishop + knight
        && b.pieces(KNIGHT).popcount() < 2)                                      // Under 2 knights
        return true;

    // Threefold
    // clang-format off
    return std::count(
        presearchHashHistory.begin(),
        presearchHashHistory.end(),
        b.hash
    ) + std::count(
        hashHistory.begin(),
        hashHistory.begin() + ply,
        b.hash
    ) >= 2; // Neither include the current hash
    // clang-format on
}

void ThreadInfo::refresh(Board& b) {
    accumulatorStack.clear();

    AccumulatorPair accumulators;
    accumulators.resetAccumulators(b);
    accumulatorStack.push(accumulators);
}

void ThreadInfo::reset() {
    deepFill(history, DEFAULT_HISTORY_VALUE);
    deepFill(conthist, DEFAULT_HISTORY_VALUE);
    deepFill(capthist, DEFAULT_HISTORY_VALUE);

    presearchHashHistory.clear();

    nodes.store(0, std::memory_order_relaxed);
    tbHits.store(0, std::memory_order_relaxed);
    seldepth  = 0;
    minNmpPly = 0;
}