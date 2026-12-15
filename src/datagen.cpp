#include "datagen.h"
#include "thread.h"
#include "../external/singularity/src/movegen.h"

#include <iostream>
#include <random>

using namespace chess;

bool is_game_over(Board& board, search::ThreadInfo& this_thread) {
    if (this_thread.is_draw(board, 0))
        return true;
    MoveList moves = movegen::generate_moves(board, movegen::ALL_MOVES);
    return moves.size() == 0;
}

void datagen::gen_fens(u64 num_fens, u64 seed, search::ThreadInfo& this_thread) {
    std::mt19937 bool_eng(seed);
    std::uniform_int_distribution<int> dist(0, 1);
    auto rand_bool = [&]() { return dist(bool_eng); };

    std::mt19937 move_eng(seed);

    u64 fens = 0;
    while (fens < num_fens) {
        Board board;
        this_thread.presearch_hash_history.clear();
        usize random_moves = datagen::RAND_MOVES + rand_bool();
        for (usize i = 0; i < random_moves; i++) {
            if (is_game_over(board, this_thread))
                break;
            MoveList moves = movegen::generate_moves(board, movegen::ALL_MOVES);
            std::uniform_int_distribution<int> dist(0, moves.size() - 1);
            board = this_thread.make_presearch_move(board, moves.begin()[dist(move_eng)]);
        }
        if (is_game_over(board, this_thread))
            continue;

        std::cout << "info string genfens " << board.fen() << std::endl;
        fens++;
    }
}
