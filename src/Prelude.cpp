#include <algorithm>
#include <chrono>
#include <ctime>
#include <ios>
#include <iostream>
#include <iterator>
#include <sstream>
#include <vector>
#include <span>
#include <fstream>
#include <string>

#include "config.h"
#include "analyst.h"
#include "tb.h"
#include "datagen.h"
#include "nnue.h"
#include "util.h"
#include "search.h"
#include "ttable.h"
#include "tunable.h"
#include "searcher.h"

using namespace chess;
using std::cout;
using std::endl;

#ifdef _MSC_VER
    #define MSVC
    #pragma push_macro("_MSC_VER")
    #undef _MSC_VER
#endif

#include "../external/incbin.h"
#include "../external/singularity/src/move.h"
#include "../external/singularity/src/board.h"
#include "../external/singularity/src/utils.h"
#include "../external/singularity/src/config.h"
#include "../external/singularity/src/movegen.h"

#ifdef MSVC
    #pragma pop_macro("_MSC_VER")
    #undef MSVC
#endif

#ifndef ANALYSTFILE
    #define ANALYSTFILE "Analyst_1.bin"
#endif

#if !defined(_MSC_VER) || defined(__clang__)
INCBIN(EVAL, EVALFILE);
INCBIN(ANALYST, ANALYSTFILE);
#endif

#ifndef EVALFILE
const std::string EVALFILE = "PLACEHOLDER NNUE EVALFILE";
#endif

// ****** MAIN ENTRY POINT, HANDLES UCI ******
int main(int argc, char* argv[]) {
    const auto load_net_from_file = [](const std::string& path) {
        auto result = [&path]() {
            std::ifstream stream(path, std::ios::binary);
            const auto buf = std::vector<char>(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
            return nnue->Load(std::as_bytes(std::span(buf)));
        }();
        if (!result) {
            std::cerr << result.Message() << std::endl;
            std::exit(1);
        }
        cout << "info string Loaded " << path << endl;
    };

    const auto load_default_net = [&]([[maybe_unused]] bool warn_msvc = false) {
#if defined(_MSC_VER) && !defined(__clang__)
        load_net_from_file(EVALFILE);
        if (warn_msvc)
            std::cerr << "WARNING: This file was compiled with MSVC, this means that an nnue was NOT embedded into the exe." << endl;
#else
        auto result = nnue->Load(std::span<const std::byte>(reinterpret_cast<const std::byte*>(gEVALData), gEVALSize));
        if (!result) {
            std::cerr << result.Message() << std::endl;
            std::exit(1);
        }
#endif
    };

    load_default_net(true);

#if defined(_MSC_VER) && !defined(__clang__)
    const bool analyst_loaded = [] {
        std::ifstream stream(ANALYSTFILE, std::ios::binary);
        const auto bytes = std::vector<char>(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        return analyst::load(std::as_bytes(std::span(bytes)));
    }();
#else
    const bool analyst_loaded = analyst::load(std::as_bytes(std::span(gANALYSTData, gANALYSTSize)));
#endif
    if (!analyst_loaded) {
        std::cerr << "Invalid or damaged Analyst 1 model: " << ANALYSTFILE << endl;
        return 1;
    }

    Board board{};

    std::string command;
    std::vector<std::string> tokens;

    movegen::initialize_movegen_databases();
    search::fill_lmr_table();

    Searcher searcher;

    TBManager tb_manager;

    const auto exists              = [&](const std::string& str, const std::string& sub) { return str.find(" " + sub + " ") != std::string::npos; };
    const auto get_value_following = [&](const std::string& str, const std::string& value, const auto& default_value) {
        std::istringstream ss(str);
        std::string token;
        while (ss >> token) {
            if (token == value) {
                ss >> token;
                return token;
            }
        }

        std::ostringstream default_ss;
        default_ss << default_value;
        return default_ss.str();
    };


    // *********** ./Prelude <ARGS> ************
    if (argc > 1) {
        std::string arg1 = argv[1];
        if (arg1 == "bench")
            search::bench();
        else if (arg1 == "tune-config") {
#ifdef TUNE
            print_tune_ob();
#endif
        }
        else if (arg1.substr(0, 7) == "genfens") {
            u64 num_fens = std::stoull(get_value_following(arg1, "genfens", 1));
            u64 seed     = std::stoull(get_value_following(arg1, "seed", std::time(nullptr)));

            cout << "info string Generating " << num_fens << " starting positions" << endl;

            datagen::gen_fens(num_fens, seed, *searcher.main_data);
        }
        return 0;
    }

    // ************ UCI ************

    cout << "Prelude ready and awaiting commands" << endl;
    while (true) {
        std::getline(std::cin, command);
        Stopwatch<std::chrono::milliseconds> command_time;
        if (command == "")
            continue;
        tokens = split(command, ' ');

        if (command == "uci") {
            prelude_config.uci_enabled = true;
            cout << "id name Prelude"
#ifdef GIT_HEAD_COMMIT_ID
                 << " (" << GIT_HEAD_COMMIT_ID << ")"
#endif
                 << endl;
            cout << "id author Quinniboi10" << endl;
            cout << "option name Threads type spin default 1 min 1 max 512" << endl;
            cout << "option name Hash type spin default 16 min 1 max 524288" << endl;
            cout << "option name Move Overhead type spin default 20 min 0 max 1000" << endl;
            cout << "option name EvalFile type string default internal" << endl;
            cout << "option name SyzygyPath type string default <empty>" << endl;
            cout << "option name SyzygyProbeDepth type spin default 1 min 1 max " << MAX_PLY << endl;
            cout << "option name SyzygyProbeLimit type spin default 32 min 3 max 32 " << endl;
            cout << "option name UCI_Chess960 type check default false" << endl;
            cout << "option name Softnodes type check default false" << endl;
            cout << "option name UseAnalyst type check default true" << endl;
#ifdef TUNE
            print_tune_uci();
#endif
            cout << "uciok" << endl;
        }
        else if (command == "ucinewgame")
            searcher.reset();
        else if (command == "isready")
            cout << "readyok" << endl;
        else if (tokens[0] == "position") {
            if (tokens[1] == "fen")
                board = Board(command.substr(13));
            else if (tokens[1] == "startpos")
                board = Board("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
            else if (tokens[1] == "kiwipete")
                board = Board("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");

            searcher.main_data->presearch_hash_history.clear();

            const int moves_idx = find(tokens, "moves");
            if (moves_idx != -1) {
                for (int i = moves_idx + 1; i < tokens.size(); i++)
                    board = searcher.main_data->make_presearch_move(board, Move(board, tokens[i]));
            }
        }
        else if (tokens[0] == "go") {
            searcher.stop();
            searcher.tt.update_age();

            usize depth = std::stoi(get_value_following(command, "depth", MAX_PLY));

            usize max_nodes  = std::stoi(get_value_following(command, "nodes", 0));
            usize soft_nodes = std::stoi(get_value_following(command, "softnodes", 0));

            // Zero is our sentinel for an absent clock. An explicit zero means time is up.
            const auto clock_ms = [&](const char* key) -> usize {
                const auto value = get_value_following(command, key, "");
                return value.empty() ? 0 : std::max(1, std::stoi(value));
            };
            const usize mtime = clock_ms("movetime");
            const usize wtime = clock_ms("wtime");
            const usize btime = clock_ms("btime");

            usize winc = std::stoi(get_value_following(command, "winc", 0));
            usize binc = std::stoi(get_value_following(command, "binc", 0));

            usize mate = std::stoi(get_value_following(command, "mate", 0));

            if (prelude_config.nodes_are_soft_nodes && max_nodes) {
                soft_nodes = max_nodes;
                max_nodes  = soft_nodes * 50;
            }

            searcher.start(board, search::SearchParams(command_time, depth, max_nodes, soft_nodes, mtime, wtime, btime, winc, binc, mate));
        }
        else if (tokens[0] == "setoption") {
            if (tokens[2] == "Threads")
                searcher.make_threads(std::stoi(tokens[find(tokens, "value") + 1]));
            else if (tokens[2] == "Hash") {
                searcher.resize_tt(std::stoi(tokens[find(tokens, "value") + 1]));
            }
            else if (tokens[2] == "Move" && tokens[3] == "Overhead")
                prelude_config.move_overhead = std::stoi(tokens[find(tokens, "value") + 1]);
            else if (tokens[2] == "EvalFile") {
                std::string value = tokens[find(tokens, "value") + 1];
                if (value == "internal")
                    load_default_net();
                else
                    load_net_from_file(value);
            }
            else if (tokens[2] == "SyzygyPath")
                tb::set_path(merge_from_index(tokens, find(tokens, "value") + 1));
            else if (tokens[2] == "SyzygyProbeDepth")
                prelude_config.syzygy_depth = std::stoi(tokens[find(tokens, "value") + 1]);
            else if (tokens[2] == "SyzygyProbeLimit") {
                prelude_config.syzygy_probe_limit = std::stoi(tokens[find(tokens, "value") + 1]);
                tb::pieces                        = std::min(tb::pieces, prelude_config.syzygy_probe_limit);
            }
            else if (tokens[2] == "UCI_Chess960")
                singularity_config.uci_chess960 = tokens[find(tokens, "value") + 1] == "true";
            else if (tokens[2] == "Softnodes")
                prelude_config.nodes_are_soft_nodes = tokens[find(tokens, "value") + 1] == "true";
            else if (tokens[2] == "UseAnalyst")
                prelude_config.use_analyst = tokens[find(tokens, "value") + 1] == "true";
#ifdef TUNE
            else
                set_tunable(tokens[2], std::stoi(tokens[find(tokens, "value") + 1]));
#endif
        }
        else if (command == "stop")
            searcher.stop();
        else if (command == "wait")
            searcher.wait_until_finished();
        else if (command == "quit") {
            searcher.stop();
            return 0;
        }


        // ************ NON-UCI ************


        else if (command == "d")
            cout << board << endl;
        else if (tokens[0] == "perft")
            movegen::perft(board, command, false);
        else if (tokens[0] == "bulk")
            movegen::perft(board, command, true);
        else if (tokens[0] == "move") {
            board = searcher.main_data->make_presearch_move(board, Move(board, tokens[1]));
        }
        else if (command == "bench")
            search::bench();
        else if (command == "debug.analyst") {
            const float p = analyst::complexity(board);
            cout << fmt::format("Analyst 1 complexity {:.9f} multiplier {:.9f}", p, analyst::time_multiplier(p)) << endl;
        }
        else if (command == "debug.eval") {
            searcher.main_data->refresh(board);
            cout << "Raw eval: " << searcher.main_data->eval(board) << endl;
        }
        else if (command == "debug.moves") {
            MoveList moves = movegen::generate_moves(board, chess::movegen::ALL_MOVES);
            for (Move m : moves)
                cout << m.str() << endl;
        }
        else if (command == "debug.gamestate") {
            cout << "Is in check: " << board.in_check() << endl;
            cout << "En passant square: " << (board.ep_square != NO_SQUARE ? board.ep_square.str() : "-") << endl;
            cout << "Half move clock: " << board.halfmove_clock << endl;
            cout << "Castling rights: { ";
            cout << board.can_castle(WHITE, KINGSIDE) << ", ";
            cout << board.can_castle(WHITE, QUEENSIDE) << ", ";
            cout << board.can_castle(BLACK, KINGSIDE) << ", ";
            cout << board.can_castle(BLACK, QUEENSIDE);
            cout << " }" << endl;
            cout << "Is draw: " << (searcher.main_data->is_draw(board, 0) ? "true" : "false") << endl;
        }
        else if (command == "debug.keyafter")
            cout << "Expected hash: 0x" << std::hex << std::uppercase << board.approximate_hash_after(Move(board, tokens[1])) << std::dec << endl;
        else if (command == "debug.probetb") {
            if (!prelude_config.tb_enabled)
                cout << "Tablebases are not enabled" << endl;
            else {
                MoveList root_moves;
                cout << "TB probe root: " << static_cast<int>(tb::probe_root(root_moves, board, false)) << endl;
                cout << "TB probe: " << static_cast<int>(tb::probe_pos(board)) << endl;
            }
        }
        else {
            std::cerr << "Unknown command: " << command << endl;
        }
    }
    return 0;
}