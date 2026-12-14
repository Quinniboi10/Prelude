#include "accumulator.h"
#include "globals.h"
#include "nnue.h"
#include "../external/singularity/src/board.h"

using namespace chess;

void AccumulatorPair::resetAccumulators(const Board& board) {
    BitBoard whitePieces = board.pieces(WHITE);
    BitBoard blackPieces = board.pieces(BLACK);

    white = nnue.hl_bias;
    black = nnue.hl_bias;

    while (whitePieces) {
        Square sq = whitePieces.pop_lsb();

        usize whiteInputFeature = NNUE::feature(WHITE, WHITE, board.read_sq(sq), sq);
        usize blackInputFeature = NNUE::feature(BLACK, WHITE, board.read_sq(sq), sq);

        for (usize i = 0; i < HL_SIZE; i++) {
            white[i] += nnue.to_hl_weights[whiteInputFeature * HL_SIZE + i];
            black[i] += nnue.to_hl_weights[blackInputFeature * HL_SIZE + i];
        }
    }

    while (blackPieces) {
        Square sq = blackPieces.pop_lsb();

        usize whiteInputFeature = NNUE::feature(WHITE, BLACK, board.read_sq(sq), sq);
        usize blackInputFeature = NNUE::feature(BLACK, BLACK, board.read_sq(sq), sq);

        for (usize i = 0; i < HL_SIZE; i++) {
            white[i] += nnue.to_hl_weights[whiteInputFeature * HL_SIZE + i];
            black[i] += nnue.to_hl_weights[blackInputFeature * HL_SIZE + i];
        }
    }
}

void AccumulatorPair::update(const Board& board, const Move m, const PieceType toPT) {
    const Color stm       = ~board.stm;
    const Square from     = m.from();
    const Square to       = m.to();
    const MoveType mt     = m.type();
    const PieceType pt    = mt == PROMOTION ? PAWN : board.read_sq(to);
    const PieceType endPT = mt == PROMOTION ? m.promo() : pt;

    if (mt == EN_PASSANT)
        addSubSub(stm, to, PAWN, from, PAWN, to + (stm == WHITE ? SOUTH : NORTH), PAWN);
    else if (mt == CASTLE) {
        const bool kingside  = to.sq > from.sq;
        const Rank back_rank = stm == WHITE ? RANK_1 : RANK_8;
        const Square king_end_sq(back_rank, kingside ? FILE_G : FILE_C);
        const Square rook_end_sq(back_rank, kingside ? FILE_F : FILE_D);
        addAddSubSub(stm, king_end_sq, KING, rook_end_sq, ROOK, from, KING, to, ROOK);
    }
    else if (toPT != NO_PIECE_TYPE)
        addSubSub(stm, to, endPT, from, pt, to, toPT);
    else
        addSub(stm, to, endPT, from, pt);
}

// All friendly, for quiets
void AccumulatorPair::addSub(Color stm, Square add, PieceType addPT, Square sub, PieceType subPT) {
    int addW = NNUE::feature(WHITE, stm, addPT, add);
    int addB = NNUE::feature(BLACK, stm, addPT, add);

    int subW = NNUE::feature(WHITE, stm, subPT, sub);
    int subB = NNUE::feature(BLACK, stm, subPT, sub);

    for (usize i = 0; i < HL_SIZE; i++) {
        white[i] += nnue.to_hl_weights[addW * HL_SIZE + i] - nnue.to_hl_weights[subW * HL_SIZE + i];
        black[i] += nnue.to_hl_weights[addB * HL_SIZE + i] - nnue.to_hl_weights[subB * HL_SIZE + i];
    }
}

// Captures
void AccumulatorPair::addSubSub(Color stm, Square add, PieceType addPT, Square sub1, PieceType subPT1, Square sub2, PieceType subPT2) {
    int addW = NNUE::feature(WHITE, stm, addPT, add);
    int addB = NNUE::feature(BLACK, stm, addPT, add);

    int subW1 = NNUE::feature(WHITE, stm, subPT1, sub1);
    int subB1 = NNUE::feature(BLACK, stm, subPT1, sub1);

    int subW2 = NNUE::feature(WHITE, ~stm, subPT2, sub2);
    int subB2 = NNUE::feature(BLACK, ~stm, subPT2, sub2);

    for (usize i = 0; i < HL_SIZE; i++) {
        white[i] += nnue.to_hl_weights[addW * HL_SIZE + i] - nnue.to_hl_weights[subW1 * HL_SIZE + i] - nnue.to_hl_weights[subW2 * HL_SIZE + i];
        black[i] += nnue.to_hl_weights[addB * HL_SIZE + i] - nnue.to_hl_weights[subB1 * HL_SIZE + i] - nnue.to_hl_weights[subB2 * HL_SIZE + i];
    }
}

// Castling
void AccumulatorPair::addAddSubSub(Color stm, Square add1, PieceType addPT1, Square add2, PieceType addPT2, Square sub1, PieceType subPT1, Square sub2, PieceType subPT2) {
    int addW1 = NNUE::feature(WHITE, stm, addPT1, add1);
    int addB1 = NNUE::feature(BLACK, stm, addPT1, add1);

    int addW2 = NNUE::feature(WHITE, stm, addPT2, add2);
    int addB2 = NNUE::feature(BLACK, stm, addPT2, add2);

    int subW1 = NNUE::feature(WHITE, stm, subPT1, sub1);
    int subB1 = NNUE::feature(BLACK, stm, subPT1, sub1);

    int subW2 = NNUE::feature(WHITE, stm, subPT2, sub2);
    int subB2 = NNUE::feature(BLACK, stm, subPT2, sub2);

    for (usize i = 0; i < HL_SIZE; i++) {
        white[i] += nnue.to_hl_weights[addW1 * HL_SIZE + i] + nnue.to_hl_weights[addW2 * HL_SIZE + i] - nnue.to_hl_weights[subW1 * HL_SIZE + i] - nnue.to_hl_weights[subW2 * HL_SIZE + i];
        black[i] += nnue.to_hl_weights[addB1 * HL_SIZE + i] + nnue.to_hl_weights[addB2 * HL_SIZE + i] - nnue.to_hl_weights[subB1 * HL_SIZE + i] - nnue.to_hl_weights[subB2 * HL_SIZE + i];
    }
}