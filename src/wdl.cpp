#include "wdl.h"
#include "search.h"

#include <cmath>
#include <algorithm>

using namespace chess;

WinRateParams win_rate_params(const Board& board) {
    int material =
        board.pieces(chess::PAWN).popcount() + 3 * board.pieces(KNIGHT).popcount() + 3 * board.pieces(BISHOP).popcount() + 5 * board.pieces(ROOK).popcount() + 9 * board.pieces(QUEEN).popcount();

    // The fitted model only uses data for material counts in [17, 78], and is anchored at count 58.
    double m = std::clamp(material, 17, 78) / 58.0;

    // Return a = p_a(material) and b = p_b(material), see github.com/official-stockfish/WDL_model
    constexpr double as[] = {2177.30347733, -5690.74324009, 4046.88245374, 217.96867263};
    constexpr double bs[] = {65.21635672, 25.03770894, -414.88998313, 719.74678223};

    double a = (((as[0] * m + as[1]) * m + as[2]) * m) + as[3];
    double b = (((bs[0] * m + bs[1]) * m + bs[2]) * m) + bs[3];

    return {a, b};
}

int win_rate_model(int v, const Board& board) {
    auto [a, b] = win_rate_params(board);

    // Return the win rate in per mille units, rounded to the nearest integer.
    return int(0.5 + 1000 / (1 + std::exp((a - static_cast<double>(v)) / b)));
}

int scale_eval(int eval, const Board& board) {
    return eval;
    // This line disables eval scaling, it will be turned back on when the engine has better performance/converts better
    auto [a, b] = win_rate_params(board);

    return std::round(100 * eval / a);
}

std::tuple<i16, i16, i16> get_wdl(const chess::Board& board, const i16 score) {
    i16 w;
    i16 d;
    i16 l;
    if (search::is_win(score)) {
        w = 1000;
        d = 0;
        l = 0;
    }
    else if (search::is_loss(score)) {
        w = 0;
        d = 0;
        l = 1000;
    }
    else {
        w = win_rate_model(score, board);
        l = win_rate_model(-score, board);
        d = 1000 - w - l;
    }

    return {w, d, l};
}
