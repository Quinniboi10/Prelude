#include "thread.h"

#include "config.h"
#include "nnue.h"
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

struct MantaRayAdapter {
    const Board& board;

    explicit MantaRayAdapter(const Board& b) :
        board(b) {
    }
    u64 Pieces(u8 side, MantaRay::Piece piece) const {
        const Color c      = side == MantaRay::White ? WHITE : BLACK;
        const PieceType pt = static_cast<PieceType>(piece);
        return this->board.pieces(c, pt).as_u64();
    }
    u64 Occupied() const {
        return this->board.pieces().as_u64();
    }
    u8 King(u8 side) const {
        const Color c = side == MantaRay::White ? WHITE : BLACK;
        return this->board.pieces(c, KING).get_lsb().sq;
    }
    u8 At(u8 square) const {
        const Square sq    = Square(square);
        const Color c      = board.read_sq_color(sq);
        const PieceType pt = board.read_sq(sq);

        const u8 manta_c = c == WHITE ? MantaRay::White : MantaRay::Black;
        if (pt == NO_PIECE_TYPE)
            return 12;
        return manta_c * 6 + pt;
    }
    u8 SideToMove() const {
        return this->board.stm == WHITE ? MantaRay::White : MantaRay::Black;
    }
};

ThreadInfo::ThreadInfo(ThreadType type, TranspositionTable& tt, std::atomic<bool>& break_flag) :
    accumulator_stack(*nnue),
    type(type),
    tt(tt),
    break_flag(break_flag) {
    deep_fill(history, HistoryEntry<MAX_HISTORY>());
    deep_fill(conthist, HistoryEntry<MAX_HISTORY>());
    deep_fill(capthist, HistoryEntry<MAX_HISTORY>());
    deep_fill(pawn_corrhist, HistoryEntry<MAX_CORRHIST>{});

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

    if ((ss - 1)->conthist != nullptr)
        (*(ss - 1)->conthist)[b.stm][b.read_sq(m.from())][m.to().sq].update(bonus);

    if ((ss - 2)->conthist != nullptr)
        (*(ss - 2)->conthist)[b.stm][b.read_sq(m.from())][m.to().sq].update(bonus);
}

void ThreadInfo::update_corrhists(const chess::Board& b, i32 depth, i32 best_score, i32 static_eval) {
    const i32 bonus = std::clamp<i32>((best_score - static_eval) * depth / (8 * ONE_PLY), -MAX_CORRHIST / 4, MAX_CORRHIST / 4);
    pawn_corrhist[b.stm][b.hash(PAWN) % CORRHIST_SIZE].update(bonus);
    nonpawn_corrhist[b.stm][b.hash(KNIGHT, BISHOP, ROOK, QUEEN, KING) % CORRHIST_SIZE].update(bonus);
}

i32 ThreadInfo::corrected_eval(const chess::Board& b) {
    const i32 static_eval = this->eval(b);

    i32 correction = 0;
    correction += this->pawn_corrhist[b.stm][b.hash(PAWN) % CORRHIST_SIZE] * PAWN_CORRHIST_WEIGHT;
    correction += this->nonpawn_corrhist[b.stm][b.hash(KNIGHT, BISHOP, ROOK, QUEEN, KING) % CORRHIST_SIZE] * NONPAWN_CORRHIST_WEIGHT;
    
    return std::clamp<i32>(static_eval + correction / 512, MATED_IN_MAX_PLY, MATE_IN_MAX_PLY);
}

Board ThreadInfo::make_presearch_move(const Board& board, Move m) {
    presearch_hash_history.insert(board.hash());

    return board.move(m);
}

std::pair<Board, ThreadStackManager> ThreadInfo::make_move(const Board& board, Move m, SearchStack* ss) {
    MantaRay::PieceDelta delta;

    const Square from = m.from();
    const Square to   = m.to();

    const MoveType mt = m.type();

    // I get to re-build board::move! Yay!
    constexpr auto as_piece = [](const PieceType pt) { return static_cast<MantaRay::Piece>(pt); };

    const u8 mr_stm = board.stm == WHITE ? MantaRay::White : MantaRay::Black;

    // Moving piece is ALWAYS removed
    delta.Remove(as_piece(board.read_sq(from)), mr_stm, from.sq);

    if (mt == STANDARD_MOVE) {
        delta.Insert(as_piece(board.read_sq(from)), mr_stm, to.sq);

        const PieceType to_pt = board.read_sq(to);
        if (to_pt != NO_PIECE_TYPE)
            delta.Remove(as_piece(to_pt), mr_stm ^ 1, to.sq);
    }
    else if (mt == PROMOTION) {
        delta.Insert(as_piece(m.promo()), mr_stm, to.sq);

        const PieceType to_pt = board.read_sq(to);
        if (to_pt != NO_PIECE_TYPE)
            delta.Remove(as_piece(to_pt), mr_stm ^ 1, to.sq);
    }
    else if (mt == EN_PASSANT) {
        delta.Insert(as_piece(PAWN), mr_stm, to.sq);
        delta.Remove(as_piece(PAWN), mr_stm ^ 1, (to + (board.stm == WHITE ? SOUTH : NORTH)).sq);
    }
    else if (mt == CASTLE) {
        delta.Remove(as_piece(ROOK), mr_stm, to.sq);

        const Rank rank      = board.stm == WHITE ? RANK_1 : RANK_8;
        const File king_file = from.sq < to.sq ? FILE_G : FILE_C;
        const File rook_file = from.sq < to.sq ? FILE_F : FILE_D;

        delta.Insert(as_piece(KING), mr_stm, Square(rank, king_file).sq);
        delta.Insert(as_piece(ROOK), mr_stm, Square(rank, rook_file).sq);
    }

    Board new_board     = board.move(m);
    (ss + 1)->from_null = false;

    accumulator_stack.Push(delta);

    return {std::piecewise_construct, std::forward_as_tuple(std::move(new_board)), std::forward_as_tuple(*this)};
}

bool ThreadInfo::can_null_move(const chess::Board& board, const SearchStack* ss) const {
    return !ss->from_null && (board.pieces(board.stm).popcount() - board.pieces(board.stm, PAWN).popcount() > 1);
}

std::pair<Board, ThreadStackManager> ThreadInfo::make_null_move(const Board& board, SearchStack* ss) {
    Board new_board     = board.null_move();
    (ss + 1)->from_null = true;

    accumulator_stack.Push(MantaRay::PieceDelta{});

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
    const bool presearch_hit = presearch_hash_history.contains(b.hash());
    const usize search_hit   = std::count(hash_history.begin(), hash_history.begin() + ply, b.hash());
    return presearch_hit || search_hit;  // Neither include the current hash
}

void ThreadInfo::refresh(const Board& b) {
    accumulator_stack.Reset(MantaRayAdapter(b));
}

i32 ThreadInfo::eval(const Board& b) {
    return accumulator_stack.Evaluate(MantaRayAdapter(b));
}
