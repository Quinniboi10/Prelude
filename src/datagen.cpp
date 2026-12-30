#include "datagen.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <iostream>
#include <fstream>
#include <random>

#include "config.h"
#include "thread.h"
#include "search.h"

#include "../external/singularity/src/movegen.h"
#include "../external/singularity/src/utils.h"
#include "../external/fmt/fmt/format.h"

using namespace chess;

bool is_game_over(Board& board, search::ThreadInfo& this_thread) {
    if (this_thread.is_draw(board, 0))
        return true;
    MoveList moves = movegen::generate_moves(board, movegen::ALL_MOVES);
    return moves.size() == 0;
}

void datagen::gen_fens(u64 num_fens, u64 seed, const std::string& book_path, search::ThreadInfo& this_thread) {
    // So I don't need to worry about div by 0
    if (num_fens == 0) {
        std::cout << "info string What." << std::endl;
        return;
    }
    
    // To avoid loading the entire book, we load the offsets to the start of the Nth FEN
    // Expect std::nullopt if we're just going from startpos
    std::vector<std::streampos> offsets;
    
    // Load the book and count # lines, populating offsets along the way
    const auto n_openings = [&]() -> std::optional<u64> {
        if (str_lower(book_path) == "none") {
            std::cout << "info string Generating without opening book" << std::endl;
            return std::nullopt;
        }
        std::ifstream book{book_path};
        if (!book.is_open()) {
            std::cerr << "Failed to open book at " << book_path << std::endl;
            return std::nullopt;
        }

        const u64 n_lines = std::ranges::count(std::istreambuf_iterator{book}, std::istreambuf_iterator<char>{}, '\n') + 1;
        offsets.reserve(n_lines);

        // After iterating over lines, the stream is at the end
        book.seekg(0);

        std::cout << "info string Approximated " << format_num(n_lines) << " openings" << std::endl;

        while (true) {
            std::string tmp;
            const std::streampos start_pos = book.tellg();
            if (!std::getline(book, tmp)) {
                break;
            }
            // Checking for '\r' in case of Windows, and allowing # for comments
            if (tmp.find_first_not_of("# \t\r") == 0) {
                offsets.push_back(start_pos);
            }
        }
        
        std::cout << "info string Loaded " << format_num(offsets.size()) << " openings" << std::endl;
        if (offsets.empty()) {
            std::cerr << "Opening book contained 0 openings, falling back to startpos" << std::endl;
            return std::nullopt;
        }
        
        return offsets.size();
    }();

    std::mt19937 rng_eng(seed);
    std::uniform_int_distribution<u64> opening_dist(0, n_openings.value_or(1) - 1);
    
    // Re-open the book for the main reads
    std::ifstream book{book_path};

    if (n_openings.has_value() && !book.is_open()) {
        std::cerr << "Initial read on opening book succeeded but subsequent read failed, this error is unrecoverable" << std::endl;
        std::exit(1);
    }
    
    std::uniform_int_distribution<int> bool_dist(0, 1);
    auto rand_bool = [&]() { return bool_dist(rng_eng); };

    // Note that this modifies this_thread
    const auto get_random_opening = [&]() -> Board {
        const auto get_random_book_fen = [&]() -> std::string {
            if (n_openings.has_value()) {
                const u64 idx = opening_dist(rng_eng);
                const std::streampos pos = offsets[idx];
                book.seekg(pos);
                std::string fen;
                std::getline(book, fen);
                return fen;
            }
            else {
                return "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
            }
        };

        // Get a pos, then play some random moves
        Board board{get_random_book_fen()};
        this_thread.presearch_hash_history.clear();
        usize random_moves = datagen::RAND_MOVES + rand_bool();
        for (usize i = 0; i < random_moves; i++) {
            if (is_game_over(board, this_thread))
                break;
            MoveList moves = movegen::generate_moves(board, movegen::ALL_MOVES);
            std::uniform_int_distribution<int> dist(0, moves.size() - 1);
            board = this_thread.make_presearch_move(board, moves.begin()[dist(rng_eng)]);
        }

        return board;
    };

    Stopwatch<std::chrono::milliseconds> time;

    this_thread.type = search::ThreadType::SECONDARY;

    u64 total_fens = 0;
    u64 fens = 0;
    while (fens < num_fens) {
        Board board = get_random_opening();
        if (is_game_over(board, this_thread))
            continue;

        total_fens++;

        // Note that TT and history is NOT clearend, but it doesn't make that much of a difference and time is money so we got to move fast!
        const i32 score = search::iterative_deepening(board, this_thread, search::SearchParams(time, MAX_PLY, 25000 * 50, 25000, 0, 0, 0, 0, 0, 0)).eval;

        if (std::abs(score) > MAX_OPENING_IMBALANCE)
            continue;

        std::cout << "info string genfens " << board.fen() << std::endl;
        fens++;
    }

    fmt::println("info string Retained {:.2f}% of positions after filtering", fens * 100.0 / total_fens);
    
    this_thread.type = search::ThreadType::MAIN;
}
