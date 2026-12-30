#include "see.h"

#include "tunable.h"

#include "../external/singularity/src/movegen.h"

using namespace chess;

bool see(const Board& b, Move m, int threshold) {
    if (m.type() != STANDARD_MOVE)
        return 0 >= threshold;

    Square from = m.from();
    Square to   = m.to();

    int swap = piece_value(b.read_sq(to)) - threshold;
    if (swap <= 0)
        return false;

    swap = piece_value(b.read_sq(from)) - swap;
    if (swap <= 0)
        return true;

    BitBoard occ       = b.pieces().disable(from).disable_unchecked(to);
    Color stm          = b.stm;
    BitBoard attackers = b.attackers_to(to, occ);
    BitBoard stm_attackers, bb;

    int res = 1;

    while (true) {
        stm = ~stm;
        attackers &= occ;

        stm_attackers = attackers & b.pieces(stm);
        if (!(stm_attackers))
            break;

        if (b.pinners(~stm) & occ) {
            stm_attackers &= ~b.pinned;
            if (!stm_attackers)
                break;
        }

        res ^= 1;

        if ((bb = stm_attackers & b.pieces(PAWN))) {
            swap = piece_value(PAWN) - swap;
            if (swap < res)
                break;
            occ.disable(bb.get_lsb());

            attackers |= movegen::get_bishop_attacks(to, occ) & b.pieces(BISHOP, QUEEN);
        }

        else if ((bb = stm_attackers & b.pieces(KNIGHT))) {
            swap = piece_value(KNIGHT) - swap;
            if (swap < res)
                break;
            occ.disable(bb.get_lsb());
        }

        else if ((bb = stm_attackers & b.pieces(BISHOP))) {
            swap = piece_value(BISHOP) - swap;
            if (swap < res)
                break;
            occ.disable(bb.get_lsb());

            attackers |= movegen::get_bishop_attacks(to, occ) & b.pieces(BISHOP, QUEEN);
        }

        else if ((bb = stm_attackers & b.pieces(ROOK))) {
            swap = piece_value(ROOK) - swap;
            if (swap < res)
                break;
            occ.disable(bb.get_lsb());

            attackers |= movegen::get_rook_attacks(to, occ) & b.pieces(ROOK, QUEEN);
        }

        else if ((bb = stm_attackers & b.pieces(QUEEN))) {
            swap = piece_value(QUEEN) - swap;
            if (swap < res)
                break;
            occ.disable(bb.get_lsb());

            attackers |= (movegen::get_bishop_attacks(to, occ) & b.pieces(BISHOP, QUEEN)) | (movegen::get_rook_attacks(to, occ) & b.pieces(ROOK, QUEEN));
        }
        else
            return (attackers & ~b.pieces(stm)) ? res ^ 1 : res;  // King capture so flip side if enemy has attackers
    }

    return res;
}