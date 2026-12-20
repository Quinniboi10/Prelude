#include "tb.h"

#include "../external/Pyrrhic/tbprobe.h"

#include <string>
#include <algorithm>
#include <iostream>

using namespace chess;
using std::cout;
using std::endl;

i32 tb::pieces;

void tb::set_path(const std::string& path) {
    prelude_config.tb_enabled = path != "<empty>";
    tb_init(path.data());
    cout << "info string found " << TB_NUM_WDL << " wdl entries" << endl;
    cout << "info string found " << TB_NUM_DTZ << " dtz entries" << endl;
    pieces = std::min(TB_LARGEST, prelude_config.syzygy_probe_limit);
}

void tb::free() {
    tb_free();
}

TableProbe tb::probe_pos(const Board& board) {
    // EP square should be 0 if there is no possible EP
    const int ep_square = board.ep_square.is_none() ? 0 : board.ep_square.sq;

    const int result = tb_probe_wdl(
        board.pieces(WHITE).as_u64(),
        board.pieces(BLACK).as_u64(),
        board.pieces(KING).as_u64(),
        board.pieces(QUEEN).as_u64(),
        board.pieces(ROOK).as_u64(),
        board.pieces(BISHOP).as_u64(),
        board.pieces(KNIGHT).as_u64(),
        board.pieces(PAWN).as_u64(),
        ep_square,
        board.stm == WHITE
    );
    switch (result) {
        case TB_WIN:
            return TableProbe::WIN;
        case TB_DRAW:
        case TB_CURSED_WIN:
        case TB_BLESSED_LOSS:
            return TableProbe::DRAW;
        case TB_LOSS:
            return TableProbe::LOSS;
        default:
            return TableProbe::FAILED;
    }
}

TableProbe tb::probe_root(MoveList& root_moves, const Board& board, bool is_repeated) {
    root_moves = MoveList{};

    const auto from_tb = [&](PyrrhicMove tb_move) {
        PieceType promo;
        if (PYRRHIC_MOVE_IS_QPROMO(tb_move))
            promo = QUEEN;
        else if (PYRRHIC_MOVE_IS_RPROMO(tb_move))
            promo = ROOK;
        else if (PYRRHIC_MOVE_IS_BPROMO(tb_move))
            promo = BISHOP;
        else if (PYRRHIC_MOVE_IS_NPROMO(tb_move))
            promo = KNIGHT;
        else
            promo = NO_PIECE_TYPE;

        const Square from = static_cast<Square>(PYRRHIC_MOVE_FROM(tb_move));
        const Square to   = static_cast<Square>(PYRRHIC_MOVE_TO(tb_move));

        if (promo != NO_PIECE_TYPE)
            return Move(from, to, promo);
        else if (PYRRHIC_MOVE_IS_ENPASS(tb_move))
            return Move(from, to, EN_PASSANT);
        else
            return Move(from, to);
    };

    TbRootMoves tb_root_moves{};

    // EP square should be 0 if there is no possible EP
    const int ep_square = board.ep_square.is_none() ? 0 : board.ep_square.sq;

    int result = tb_probe_root_dtz(
        board.pieces(WHITE).as_u64(),
        board.pieces(BLACK).as_u64(),
        board.pieces(KING).as_u64(),
        board.pieces(QUEEN).as_u64(),
        board.pieces(ROOK).as_u64(),
        board.pieces(BISHOP).as_u64(),
        board.pieces(KNIGHT).as_u64(),
        board.pieces(PAWN).as_u64(),
        board.halfmove_clock,
        ep_square,
        board.stm == WHITE,
        is_repeated,
        &tb_root_moves
    );

    if (result == 0) {
        cout << "info string DTZ probe failed, attempting WDL" << endl;

        result = tb_probe_root_wdl(
            board.pieces(WHITE).as_u64(),
            board.pieces(BLACK).as_u64(),
            board.pieces(KING).as_u64(),
            board.pieces(QUEEN).as_u64(),
            board.pieces(ROOK).as_u64(),
            board.pieces(BISHOP).as_u64(),
            board.pieces(KNIGHT).as_u64(),
            board.pieces(PAWN).as_u64(),
            board.halfmove_clock,
            ep_square,
            board.stm == WHITE,
            false,
            &tb_root_moves
        );
    }

    // Terminal state at root or failed probe
    if (result == 0 || tb_root_moves.size == 0)
        return TableProbe::FAILED;

    // Sort moves by given rank
    std::sort(&tb_root_moves.moves[0], &tb_root_moves.moves[tb_root_moves.size], [](auto a, auto b) { return a.tbRank > b.tbRank; });

    TableProbe wdl;
    i32 min_rank;

    const TbRootMove& best = tb_root_moves.moves[0];

    static constexpr i32 TB_MAX_DTZ = 262144;
    static constexpr i32 WIN_BOUND  = TB_MAX_DTZ - 100;
    static constexpr i32 DRAW_BOUND = -TB_MAX_DTZ + 101;

    if (best.tbRank >= WIN_BOUND) {
        wdl      = TableProbe::WIN;
        min_rank = WIN_BOUND;
    }
    else if (best.tbRank >= DRAW_BOUND) {
        wdl      = TableProbe::DRAW;
        min_rank = DRAW_BOUND;
    }
    else {
        wdl      = TableProbe::LOSS;
        min_rank = -TB_MAX_DTZ;
    }

    for (usize i = 0; i < tb_root_moves.size; i++) {
        TbRootMove& m = tb_root_moves.moves[i];
        if (m.tbRank < min_rank)
            break;
        const Move move = from_tb(m.move);
        if (!move.is_null())
            root_moves.add(move);
    }

    return wdl;
}