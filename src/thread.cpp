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

ThreadInfo::ThreadInfo(ThreadType type, TranspositionTable& tt, std::atomic<bool>& break_flag) :
    type(type),
    tt(tt),
    break_flag(break_flag) {
    deep_fill(history, DEFAULT_HISTORY_VALUE);
    deep_fill(conthist, DEFAULT_HISTORY_VALUE);
    deep_fill(capthist, DEFAULT_HISTORY_VALUE);
    break_flag.store(false, std::memory_order_relaxed);

    nodes          = 0;
    tb_hits        = 0;
    seldepth       = 0;
    min_root_score = -MATE_SCORE;
    max_root_score = MATE_SCORE;
    min_nmp_ply    = 0;
}
ThreadInfo::ThreadInfo(const ThreadInfo& other) :
    history(other.history),
    conthist(other.conthist),
    accumulator_stack(other.accumulator_stack),
    presearch_hash_history(other.presearch_hash_history),
    hash_history(other.hash_history),
    type(other.type),
    tt(other.tt),
    break_flag(other.break_flag),
    seldepth(other.seldepth),
    min_root_score(other.min_root_score),
    max_root_score(other.max_root_score),
    root_moves(other.root_moves),
    min_nmp_ply(other.min_nmp_ply) {
    nodes.store(other.nodes.load(std::memory_order_relaxed), std::memory_order_relaxed);
    tb_hits.store(other.tb_hits.load(std::memory_order_relaxed), std::memory_order_relaxed);
}

i64 ThreadInfo::get_quiet_history(Board& b, SearchStack* ss, Move m) const {
    i64 res = get_hist(b.stm, m);
    if (ss != nullptr && (ss - 1)->conthist != nullptr)
        res += get_conthist((ss - 1)->conthist, b, m);
    if (ss != nullptr && (ss - 2)->conthist != nullptr)
        res += get_conthist((ss - 2)->conthist, b, m);

    return res;
}

void ThreadInfo::update_conthist(SearchStack* ss, Board& b, Move m, int bonus) {
    traced_assert(ss != nullptr);

    auto update_entry = [&](int& entry) {
        int clamped_bonus = std::clamp<i32>(bonus, -MAX_HISTORY, MAX_HISTORY);
        entry += clamped_bonus - entry * std::abs(clamped_bonus) / MAX_HISTORY;
    };

    if ((ss - 1)->conthist != nullptr)
        update_entry((*(ss - 1)->conthist)[b.stm][b.read_sq(m.from())][m.to().sq]);

    if ((ss - 2)->conthist != nullptr)
        update_entry((*(ss - 2)->conthist)[b.stm][b.read_sq(m.from())][m.to().sq]);
}

Board ThreadInfo::make_presearch_move(const Board& board, Move m) {
    presearch_hash_history.insert(board.hash);

    return board.move(m);
}

std::pair<Board, ThreadStackManager> ThreadInfo::make_move(const Board& board, Move m, SearchStack* ss) {
    Board new_board     = board.move(m);
    (ss + 1)->from_null = false;

    accumulator_stack.push(accumulator_stack.top());
    accumulator_stack.top_as_reference().update(new_board, m, board.read_sq(m.to()));

    return {std::piecewise_construct, std::forward_as_tuple(std::move(new_board)), std::forward_as_tuple(*this)};
}

bool ThreadInfo::can_null_move(const chess::Board& board, const SearchStack* ss) const {
    return !ss->from_null && (board.pieces(board.stm).popcount() - board.pieces(board.stm, PAWN).popcount() > 1);
}

std::pair<Board, ThreadStackManager> ThreadInfo::make_null_move(const Board& board, SearchStack* ss) {
    Board new_board     = board.null_move();
    (ss + 1)->from_null = true;

    accumulator_stack.push(accumulator_stack.top());

    return {std::piecewise_construct, std::forward_as_tuple(std::move(new_board)), std::forward_as_tuple(*this)};
}

bool ThreadInfo::is_draw(chess::Board& b, usize ply) {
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
    const bool presearch_hit = presearch_hash_history.contains(b.hash);
    const usize search_hit   = std::count(hash_history.begin(), hash_history.begin() + ply, b.hash);
    return presearch_hit || search_hit;  // Neither include the current hash
}

void ThreadInfo::refresh(Board& b) {
    accumulator_stack.clear();

    AccumulatorPair accumulators;
    accumulators.reset_accumulators(b);
    accumulator_stack.push(accumulators);
}

void ThreadInfo::reset() {
    deep_fill(history, DEFAULT_HISTORY_VALUE);
    deep_fill(conthist, DEFAULT_HISTORY_VALUE);
    deep_fill(capthist, DEFAULT_HISTORY_VALUE);

    presearch_hash_history.clear();

    nodes.store(0, std::memory_order_relaxed);
    tb_hits.store(0, std::memory_order_relaxed);
    seldepth    = 0;
    min_nmp_ply = 0;
}