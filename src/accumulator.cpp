#include "accumulator.h"
#include "globals.h"
#include "nnue.h"
#include "../external/singularity/src/board.h"

using namespace chess;

void AccumulatorPair::reset_accumulators(const Board& board) {
    BitBoard white_pieces = board.pieces(WHITE);
    BitBoard black_pieces = board.pieces(BLACK);

    white = nnue.hl_bias;
    black = nnue.hl_bias;

    while (white_pieces) {
        Square sq = white_pieces.pop_lsb();

        usize white_input_feature = NNUE::feature(WHITE, WHITE, board.read_sq(sq), sq);
        usize black_input_feature = NNUE::feature(BLACK, WHITE, board.read_sq(sq), sq);

        for (usize i = 0; i < HL_SIZE; i++) {
            white[i] += nnue.to_hl_weights[white_input_feature * HL_SIZE + i];
            black[i] += nnue.to_hl_weights[black_input_feature * HL_SIZE + i];
        }
    }

    while (black_pieces) {
        Square sq = black_pieces.pop_lsb();

        usize white_input_feature = NNUE::feature(WHITE, BLACK, board.read_sq(sq), sq);
        usize black_input_feature = NNUE::feature(BLACK, BLACK, board.read_sq(sq), sq);

        for (usize i = 0; i < HL_SIZE; i++) {
            white[i] += nnue.to_hl_weights[white_input_feature * HL_SIZE + i];
            black[i] += nnue.to_hl_weights[black_input_feature * HL_SIZE + i];
        }
    }
}

void AccumulatorPair::update(const Board& board, const Move m, const PieceType to_pt) {
    const Color stm        = ~board.stm;
    const Square from      = m.from();
    const Square to        = m.to();
    const MoveType mt      = m.type();
    const PieceType pt     = mt == PROMOTION ? PAWN : board.read_sq(to);
    const PieceType end_pt = mt == PROMOTION ? m.promo() : pt;

    if (mt == EN_PASSANT)
        add_sub_sub(stm, to, PAWN, from, PAWN, to + (stm == WHITE ? SOUTH : NORTH), PAWN);
    else if (mt == CASTLE) {
        const bool kingside  = to.sq > from.sq;
        const Rank back_rank = stm == WHITE ? RANK_1 : RANK_8;
        const Square king_end_sq(back_rank, kingside ? FILE_G : FILE_C);
        const Square rook_end_sq(back_rank, kingside ? FILE_F : FILE_D);
        add_add_sub_sub(stm, king_end_sq, KING, rook_end_sq, ROOK, from, KING, to, ROOK);
    }
    else if (to_pt != NO_PIECE_TYPE)
        add_sub_sub(stm, to, end_pt, from, pt, to, to_pt);
    else
        add_sub(stm, to, end_pt, from, pt);
}

// All friendly, for quiets
void AccumulatorPair::add_sub(Color stm, Square add, PieceType add_pt, Square sub, PieceType sub_pt) {
    int add_w = NNUE::feature(WHITE, stm, add_pt, add);
    int add_b = NNUE::feature(BLACK, stm, add_pt, add);

    int sub_w = NNUE::feature(WHITE, stm, sub_pt, sub);
    int sub_b = NNUE::feature(BLACK, stm, sub_pt, sub);

    for (usize i = 0; i < HL_SIZE; i++) {
        white[i] += nnue.to_hl_weights[add_w * HL_SIZE + i] - nnue.to_hl_weights[sub_w * HL_SIZE + i];
        black[i] += nnue.to_hl_weights[add_b * HL_SIZE + i] - nnue.to_hl_weights[sub_b * HL_SIZE + i];
    }
}

// Captures
void AccumulatorPair::add_sub_sub(Color stm, Square add, PieceType add_pt, Square sub1, PieceType sub_pt1, Square sub2, PieceType sub_pt2) {
    int add_w = NNUE::feature(WHITE, stm, add_pt, add);
    int add_b = NNUE::feature(BLACK, stm, add_pt, add);

    int sub_w1 = NNUE::feature(WHITE, stm, sub_pt1, sub1);
    int sub_b1 = NNUE::feature(BLACK, stm, sub_pt1, sub1);

    int sub_w2 = NNUE::feature(WHITE, ~stm, sub_pt2, sub2);
    int sub_b2 = NNUE::feature(BLACK, ~stm, sub_pt2, sub2);

    for (usize i = 0; i < HL_SIZE; i++) {
        white[i] += nnue.to_hl_weights[add_w * HL_SIZE + i] - nnue.to_hl_weights[sub_w1 * HL_SIZE + i] - nnue.to_hl_weights[sub_w2 * HL_SIZE + i];
        black[i] += nnue.to_hl_weights[add_b * HL_SIZE + i] - nnue.to_hl_weights[sub_b1 * HL_SIZE + i] - nnue.to_hl_weights[sub_b2 * HL_SIZE + i];
    }
}

// Castling
void AccumulatorPair::add_add_sub_sub(Color stm, Square add1, PieceType add_pt1, Square add2, PieceType add_pt2, Square sub1, PieceType sub_pt1, Square sub2, PieceType sub_pt2) {
    int add_w1 = NNUE::feature(WHITE, stm, add_pt1, add1);
    int add_b1 = NNUE::feature(BLACK, stm, add_pt1, add1);

    int add_w2 = NNUE::feature(WHITE, stm, add_pt2, add2);
    int add_b2 = NNUE::feature(BLACK, stm, add_pt2, add2);

    int sub_w1 = NNUE::feature(WHITE, stm, sub_pt1, sub1);
    int sub_b1 = NNUE::feature(BLACK, stm, sub_pt1, sub1);

    int sub_w2 = NNUE::feature(WHITE, stm, sub_pt2, sub2);
    int sub_b2 = NNUE::feature(BLACK, stm, sub_pt2, sub2);

    for (usize i = 0; i < HL_SIZE; i++) {
        white[i] += nnue.to_hl_weights[add_w1 * HL_SIZE + i] + nnue.to_hl_weights[add_w2 * HL_SIZE + i] - nnue.to_hl_weights[sub_w1 * HL_SIZE + i] - nnue.to_hl_weights[sub_w2 * HL_SIZE + i];
        black[i] += nnue.to_hl_weights[add_b1 * HL_SIZE + i] + nnue.to_hl_weights[add_b2 * HL_SIZE + i] - nnue.to_hl_weights[sub_b1 * HL_SIZE + i] - nnue.to_hl_weights[sub_b2 * HL_SIZE + i];
    }
}