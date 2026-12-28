#include "board.h"

#include <stdexcept>
#include <ostream>
#include <random>
#include <deque>
#include <tuple>
#include <ios>

#include "bitboard.h"
#include "movegen.h"
#include "assert.h"
#include "square.h"
#include "config.h"
#include "utils.h"
#include "move.h"

namespace chess {
    namespace {
        const auto [PIECE_ZTABLE, EP_ZTABLE, STM_ZHASH, CASTLING_ZTABLE] = []() {
            // Initialize the generator
            std::mt19937_64 engine(69420);

            MultiArray<u64, 2, 6, 64> piece_table;
            std::array<u64, 64> ep_table;
            std::array<u64, 16> castling_table;

            // Fill piece table
            for (auto& stm : piece_table)
                for (auto& pt : stm)
                    for (u64& piece : pt)
                        piece = engine();

            // Fill EP table
            for (u64& ep : ep_table)
                ep = engine();

            // Fill STM hash
            u64 stm_hash = engine();

            // Fill castling table
            for (u64& right : castling_table)
                right = engine();

            return std::make_tuple(piece_table, ep_table, stm_hash, castling_table);
        }();
    }

    std::tuple<Color, PieceType> Board::parse_piece_char(char c) {
        const bool is_upper = c >= 'A' && c <= 'Z';
        // Convert to lowercase
        if (is_upper)
            c += 'a' - 'A';

        PieceType pt;
        switch (c) {
            case 'p':
                pt = PAWN;
                break;
            case 'n':
                pt = KNIGHT;
                break;
            case 'b':
                pt = BISHOP;
                break;
            case 'r':
                pt = ROOK;
                break;
            case 'q':
                pt = QUEEN;
                break;
            case 'k':
                pt = KING;
                break;
            default:
                throw std::runtime_error("Failed to convert char to piece. Unexpected char: " + std::to_string(c));
        }

        return std::make_tuple(is_upper ? WHITE : BLACK, pt);
    }

    std::tuple<Color, CastlingSide, Square> Board::parse_castling_char(char c) const {
        const bool is_upper = c >= 'A' && c <= 'Z';
        // Convert to lowercase
        if (is_upper)
            c += 'a' - 'A';

        const Color color = is_upper ? WHITE : BLACK;

        const bool is_kingside  = c == 'k' || this->pieces(color, KING).get_lsb().file() > c - 'a';
        const CastlingSide side = is_kingside ? KINGSIDE : QUEENSIDE;

        const Direction dir  = side == KINGSIDE ? EAST : WEST;
        const Square king_sq = this->pieces(color, KING).get_lsb();

        const BitBoard rook_bb = this->pieces(color, ROOK);

        Square rook_sq = king_sq;
        do {
            rook_sq += dir;
        } while (rook_bb.read_sq(rook_sq) == false);

        return std::make_tuple(color, side, rook_sq);
    }

    void Board::clear_mailbox() {
        for (int i = 0; i < 64; i++) {
            this->mailbox[i] = NO_PIECE_TYPE;
        }
    }

    void Board::update_check_pin_attack() {
        const BitBoard king_bb = this->pieces(this->stm, KING);
        const Square king_sq   = king_bb.get_lsb();

        const BitBoard friendly    = this->pieces(this->stm);
        const BitBoard enemy_diag  = this->pieces(~this->stm, BISHOP, QUEEN);
        const BitBoard enemy_ortho = this->pieces(~this->stm, ROOK, QUEEN);

        const BitBoard occ = this->pieces();

        // *** SLIDER ATTACKS ***
        const BitBoard ortho_checks = enemy_ortho & movegen::get_rook_attacks(king_sq, occ.as_u64());
        const BitBoard diag_checks  = enemy_diag & movegen::get_bishop_attacks(king_sq, occ.as_u64());

        BitBoard slider_checks = ortho_checks | diag_checks;

        // *** KNIGHT ATTACKS ***
        const BitBoard knight_checks = pieces(~stm, KNIGHT) & movegen::KNIGHT_ATTACKS[king_sq.sq];

        // *** PAWN ATTACKS ***
        const Direction pawn_push_dir = this->stm == WHITE ? NORTH : SOUTH;
        const BitBoard pawn_checks = ((king_bb & ~movegen::mask(FILE_H)).shift(pawn_push_dir + EAST) | (king_bb & ~movegen::mask(FILE_A)).shift(pawn_push_dir + WEST)) & this->pieces(~this->stm, PAWN);

        this->checkers   = knight_checks | slider_checks | knight_checks | pawn_checks;
        this->check_mask = knight_checks | pawn_checks;

        while (slider_checks)
            this->check_mask |= movegen::line_segment(king_sq, slider_checks.pop_lsb());

        if (this->check_mask.as_u64() == 0)
            this->check_mask = -1;

        // *** PINNED PIECE LOGIC ***
        const auto recompute_pinners = [this, occ](const Color c) {
            const Square king_sq = this->pieces(c, KING).get_lsb();

            const BitBoard friendly = this->pieces(c);

            const BitBoard enemy_diag  = this->pieces(~c, BISHOP, QUEEN);
            const BitBoard enemy_ortho = this->pieces(~c, ROOK, QUEEN);

            const BitBoard ortho_xrays = movegen::get_xray_rook_attacks(king_sq, occ, friendly) & enemy_ortho;
            const BitBoard diag_xrays  = movegen::get_xray_bishop_attacks(king_sq, occ, friendly) & enemy_diag;

            BitBoard pinners   = ortho_xrays | diag_xrays;
            this->pinner_bb[c] = pinners;
        };

        recompute_pinners(WHITE);
        recompute_pinners(BLACK);

        BitBoard pinners = this->pinners(stm);
        this->pinned     = 0;
        while (pinners > 0)
            this->pinned |= movegen::line_segment(pinners.pop_lsb(), king_sq) & friendly;
    }

    bool Board::move_allows_ep(const PieceType from, const Move m) const {
        const Square to = m.to();
        return from == PAWN && m.ranks_moved() == 2 && (pieces(~stm, PAWN) & ((to.as_bb() & ~movegen::mask(FILE_H)).shift(EAST) | (to.as_bb() & ~movegen::mask(FILE_A)).shift(WEST)));
    }

    int castle_idx(const Color c, const CastlingSide side) {
        return 2 * c + side;
    }

    void Board::clear_sq(const Square sq, const Color c, const PieceType pt) {
        this->piece_bb[pt].disable(sq);
        this->color_bb[c].disable(sq);

        this->mailbox[sq.sq] = NO_PIECE_TYPE;

        update_hash(sq, c, pt);
    }

    void Board::set_sq(const Square sq, const Color c, const PieceType pt) {
        this->piece_bb[pt].enable(sq);
        this->color_bb[c].enable(sq);

        this->mailbox[sq.sq] = pt;

        update_hash(sq, c, pt);
    }

    void Board::update_hash(Square sq, Color c, PieceType pt) {
        this->full_hash ^= PIECE_ZTABLE[c][pt][sq.sq];

        this->piece_hashes[pt] ^= PIECE_ZTABLE[c][pt][sq.sq];
    }

    u64 Board::hash_ep() const {
        if (this->ep_square.is_none())
            return 0;
        return EP_ZTABLE[this->ep_square.sq];
    }

    PieceType Board::read_sq(const Square sq) const {
        return this->mailbox[sq.sq];
    }

    Color Board::read_sq_color(const Square sq) const {
        return this->pieces(WHITE).read_sq(sq) ? WHITE : BLACK;
    }

    char Board::read_sq_char(const Square sq) const {
        const bool is_white = this->read_sq_color(sq) == WHITE;
        const PieceType pt  = this->read_sq(sq);
        switch (pt) {
            case PAWN:
                return is_white ? 'P' : 'p';
            case KNIGHT:
                return is_white ? 'N' : 'n';
            case BISHOP:
                return is_white ? 'B' : 'b';
            case ROOK:
                return is_white ? 'R' : 'r';
            case QUEEN:
                return is_white ? 'Q' : 'q';
            case KING:
                return is_white ? 'K' : 'k';
            default:
                return ' ';
        }
    }

    Board::Board(const std::string& fen) {
        // Clear mailbox
        this->clear_mailbox();

        std::vector<std::string> tokens = split(fen, ' ');

        // Position parsing
        std::deque<char> pos(tokens[0].begin(), tokens[0].end());

        for (int rank = 7; rank >= 0; rank--) {
            for (int file = 0; file < 8; file++) {
                const Square sq = Square(static_cast<Rank>(rank), static_cast<File>(file));
                const char c    = pos.front();
                pos.pop_front();

                // Parse the case of skipping
                int as_num = c - '0';
                if (as_num > 0 && as_num <= 9)
                    file += as_num - 1;
                // Assume it's a parsable char, otherwise it's the user's fault
                else {
                    const auto [color, pt] = parse_piece_char(c);
                    this->set_sq(sq, color, pt);
                }
            }
            // Eat the '/' delim char
            if (rank > 0)
                pos.pop_front();
        }

        // STM parsing
        this->stm = tokens[1][0] == 'w' ? WHITE : BLACK;

        // Castling
        std::string s         = tokens[2];
        this->castling_rights = {NO_SQUARE, NO_SQUARE, NO_SQUARE, NO_SQUARE};
        if (s[0] != '-') {
            while (s[0] != '\0') {
                const auto [color, side, rook_sq] = parse_castling_char(s[0]);

                this->castling_rights[castle_idx(color, side)] = rook_sq;

                s = s.substr(1, s.length() - 1);
            }
        }

        // Check for FRC conditions
        for (const Color c : {WHITE, BLACK}) {
            for (const CastlingSide side : {KINGSIDE, QUEENSIDE}) {
                const Square sq = this->castle_sq(c, side);
                if (!sq.is_none() && (this->pieces(c, KING).get_lsb().file() != FILE_E || (sq.file() != FILE_A && sq.file() != FILE_H))) {
                    singularity_config.uci_chess960 = true;
                    goto end_frc_check;
                }
            }
        }
end_frc_check:

        // EP
        if (tokens[3][0] == '-')
            this->ep_square = NO_SQUARE;
        else
            this->ep_square = Square(tokens[3]);

        // Move clocks
        this->halfmove_clock = tokens.size() > 4 ? std::stoi(tokens[4]) : 0;
        this->fullmove_clock = tokens.size() > 5 ? std::stoi(tokens[5]) : 1;

        this->recompute_hash();
        this->update_check_pin_attack();
    }

    BitBoard Board::pieces() const {
        return this->pieces(WHITE) | this->pieces(BLACK);
    }

    BitBoard Board::pieces(const Color c) const {
        return this->color_bb[c];
    }

    BitBoard Board::pinners(const Color c) const {
        return this->pinner_bb[c];
    }

    void Board::recompute_hash() {
        this->full_hash = 0;
        std::ranges::fill(this->piece_hashes, 0);

        for (const Color c : COLORS) {
            for (const PieceType pt : PIECE_TYPES) {
                BitBoard pcs = this->pieces(c, pt);

                while (pcs) {
                    const Square sq = pcs.pop_lsb();
                    this->update_hash(sq, c, pt);
                }
            }
        }

        this->full_hash ^= hash_castling();
        this->full_hash ^= hash_ep();

        if (this->stm == BLACK)
            this->full_hash ^= STM_ZHASH;
    }

    u64 Board::approximate_hash_after(const Move m) const {
        u64 hash = this->full_hash ^ STM_ZHASH;

        if (m.is_null())
            return hash;

        const Color stm  = this->stm;
        const Color nstm = ~this->stm;

        const Square from = m.from();
        const Square to   = m.to();

        const PieceType pt    = this->read_sq(from);
        const PieceType to_pt = this->read_sq(to);

        hash ^= this->hash_ep();

        // From/to
        hash ^= PIECE_ZTABLE[stm][pt][from.sq];
        hash ^= PIECE_ZTABLE[stm][pt][to.sq];

        // Double push
        if (this->move_allows_ep(pt, m))
            hash ^= EP_ZTABLE[(stm == WHITE ? from + NORTH : from + SOUTH).sq];

        // Capture
        if (to_pt != NO_PIECE_TYPE)
            hash ^= PIECE_ZTABLE[nstm][to_pt][to.sq];

        return hash;
    }

    u64 Board::hash() const {
        return this->full_hash;
    }

    u64 Board::hash_castling() const {
        constexpr usize whiteK = 0b1000;
        constexpr usize whiteQ = 0b0100;
        constexpr usize blackK = 0b0010;
        constexpr usize blackQ = 0b0001;

        usize flags = 0;

        if (this->can_castle(WHITE, KINGSIDE))
            flags |= whiteK;
        if (this->can_castle(WHITE, QUEENSIDE))
            flags |= whiteQ;
        if (this->can_castle(BLACK, KINGSIDE))
            flags |= blackK;
        if (this->can_castle(BLACK, QUEENSIDE))
            flags |= blackQ;

        return CASTLING_ZTABLE[flags];
    }

    bool Board::in_check() const {
        return this->checkers > 0;
    }

    bool Board::is_capture(const Move m) const {
        return this->pieces(~this->stm).read_sq(m.to()) || m.type() == EN_PASSANT;
    }

    bool Board::can_castle(const Color c) const {
        return this->can_castle(c, KINGSIDE) || this->can_castle(c, QUEENSIDE);
    }

    bool Board::can_castle(const Color c, const CastlingSide side) const {
        return this->castling_rights[castle_idx(c, side)] != NO_SQUARE;
    }

    void Board::revoke_castle(const Color c) {
        this->revoke_castle(c, KINGSIDE);
        this->revoke_castle(c, QUEENSIDE);
    }

    void Board::revoke_castle(const Color c, const CastlingSide side) {
        this->castling_rights[castle_idx(c, side)] = NO_SQUARE;
    }

    Square Board::castle_sq(const Color c, const CastlingSide side) const {
        return this->castling_rights[castle_idx(c, side)];
    }

    Board Board::move(const Move m) const {
        Board b = *this;

        b.full_hash ^= b.hash_castling();
        b.full_hash ^= b.hash_ep();

        b.ep_square = NO_SQUARE;

        const Square from = m.from();
        const Square to   = m.to();

        const MoveType mt  = m.type();
        const PieceType pt = this->read_sq(from);

        const PieceType to_pt = this->read_sq(to);

        b.clear_sq(from, this->stm, pt);

        if (to_pt != NO_PIECE_TYPE && mt != CASTLE)
            b.clear_sq(to, ~this->stm, to_pt);

        if (mt == STANDARD_MOVE) {
            b.set_sq(to, this->stm, pt);

            if (b.move_allows_ep(pt, m))
                b.ep_square = stm == WHITE ? from + NORTH : from + SOUTH;
        }
        else if (mt == PROMOTION) {
            b.set_sq(to, this->stm, m.promo());
        }
        else if (mt == CASTLE) {
            traced_assert(to_pt == ROOK);
            b.clear_sq(to, this->stm, ROOK);

            const Rank rank      = this->stm == WHITE ? RANK_1 : RANK_8;
            const File king_file = from.sq < to.sq ? FILE_G : FILE_C;
            const File rook_file = from.sq < to.sq ? FILE_F : FILE_D;

            b.set_sq(Square(rank, king_file), this->stm, KING);
            b.set_sq(Square(rank, rook_file), this->stm, ROOK);
        }
        else if (mt == EN_PASSANT) {
            b.clear_sq(to + (stm == WHITE ? SOUTH : NORTH), ~this->stm, PAWN);
            b.set_sq(to, this->stm, pt);
        }

        if (pt == ROOK) {
            const CastlingSide side = from.sq > pieces(stm, KING).get_lsb().sq ? KINGSIDE : QUEENSIDE;
            const Square sq         = this->castle_sq(stm, side);
            if (from == sq)
                b.revoke_castle(this->stm, side);
        }
        else if (pt == KING)
            b.revoke_castle(this->stm);
        if (to_pt == ROOK) {
            const CastlingSide side = to.sq > pieces(~stm, KING).get_lsb().sq ? KINGSIDE : QUEENSIDE;
            const Square sq         = this->castle_sq(~stm, side);
            if (to == sq)
                b.revoke_castle(~this->stm, side);
        }

        if (pt == PAWN || (to_pt != NO_PIECE_TYPE && mt != CASTLE))
            b.halfmove_clock = 0;
        else
            b.halfmove_clock++;

        // Increment the fullmove clock if black just moved
        if (b.stm == BLACK)
            b.fullmove_clock++;

        b.stm = ~this->stm;

        b.full_hash ^= b.hash_castling();
        b.full_hash ^= b.hash_ep();
        b.full_hash ^= STM_ZHASH;

        b.update_check_pin_attack();

        return b;
    }

    Board Board::null_move() const {
        Board b = *this;

        // EP
        b.full_hash ^= b.hash_ep();
        b.ep_square = NO_SQUARE;

        // STM
        b.stm = ~this->stm;
        b.full_hash ^= STM_ZHASH;

        b.update_check_pin_attack();

        return b;
    }

    std::string Board::fen() const {
        std::string res = "";

        // Position
        for (int rank = 7; rank >= 0; rank--) {
            int skip = 0;
            for (int file = 0; file < 8; file++) {
                const Square sq(rank * 8 + file);
                const char piece = this->read_sq_char(sq);
                if (piece == ' ')
                    skip++;
                else {
                    if (skip > 0) {
                        res += std::to_string(skip);
                        skip = 0;
                    }
                    res += piece;
                }
            }
            if (skip > 0)
                res += std::to_string(skip);
            if (rank > 0)
                res += "/";
        }

        // Side to move
        if (this->stm == WHITE)
            res += " w ";
        else
            res += " b ";

        // Castling
        std::string castling = "";
        if (this->can_castle(WHITE, KINGSIDE))
            castling += "K";
        if (this->can_castle(WHITE, QUEENSIDE))
            castling += "Q";
        if (this->can_castle(BLACK, KINGSIDE))
            castling += "k";
        if (this->can_castle(BLACK, QUEENSIDE))
            castling += "q";

        if (castling.empty())
            res += "- ";
        else
            res += castling + " ";

        // En passant
        if (this->ep_square.is_none())
            res += "-";
        else
            res += this->ep_square.str();

        // Clocks
        res += " " + std::to_string(this->halfmove_clock);
        res += " " + std::to_string(this->fullmove_clock);

        return res;
    }

    BitBoard Board::attackers_to(const Square sq) const {
        return this->attackers_to(sq, this->pieces());
    }

    BitBoard Board::attackers_to(const Square sq, const BitBoard occ) const {
        return (movegen::get_rook_attacks(sq, occ) & pieces(ROOK, QUEEN)) | (movegen::get_bishop_attacks(sq, occ) & pieces(BISHOP, QUEEN)) | (movegen::pawn_attacks_bb(WHITE, sq) & pieces(BLACK, PAWN))
             | (movegen::pawn_attacks_bb(BLACK, sq) & pieces(WHITE, PAWN)) | (movegen::knight_attacks_bb(sq) & pieces(KNIGHT)) | (movegen::king_attacks_bb(sq) & pieces(KING));
    }

    std::ostream& operator<<(std::ostream& os, const Board& board) {
        const auto push_line_info = [&](int line) {
            if (line == 1)
                os << "FEN: " << board.fen();
            else if (line == 2)
                os << "Hash: 0x" << std::hex << std::uppercase << board.hash() << std::dec;
            else if (line == 2)
                os << "En passant: " << (board.ep_square.is_none() ? "-" : board.ep_square.str());
            else if (line == 3) {
                std::string s = "";
                if (board.can_castle(WHITE, KINGSIDE))
                    s += "K";
                if (board.can_castle(WHITE, QUEENSIDE))
                    s += "Q";
                if (board.can_castle(BLACK, KINGSIDE))
                    s += "k";
                if (board.can_castle(BLACK, QUEENSIDE))
                    s += "q";
                os << "Castling rights: " + (s.empty() ? "-" : s);
            }
            else if (line == 4)
                os << std::to_string(board.checkers.popcount()) + " checkers";
            else if (line == 5)
                os << std::to_string(board.pinned.popcount()) + " pinned pieces";
            else if (line == 6)
                os << "Chess960 mode: " << (singularity_config.uci_chess960 ? "ENABLED" : "DISABLED");
        };

        os << "\u250c\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2510\n";

        for (int rank = 7; rank >= 0; rank--) {
            os << "\u2502 ";
            for (int file = 0; file < 8; file++) {
                const auto sq    = static_cast<Square>(rank * 8 + file);
                const auto color = board.pieces(WHITE).read_sq(sq) ? "\x1b[38;2;255;165;0m" : "\x1b[38;2;50;90;200m";

                os << color << board.read_sq_char(sq) << "\x1b[0m ";
            }
            os << "\u2502 " << rank + 1 << "   ";
            push_line_info(8 - rank);
            os << "\n";
        }
        os << "\u2514\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2500\u2518\n";
        os << "  a b c d e f g h\n";
        return os;
    }
}
