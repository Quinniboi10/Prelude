#include <algorithm>
#include <chrono>
#include <ios>
#include <iostream>
#include <sstream>
#include <vector>
#include <bitset>
#include <atomic>
#include <thread>
#include <string>

#include "tb.h"
#include "util.h"
#include "nnue.h"
#include "types.h"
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

#if !defined(_MSC_VER) || defined(__clang__)
INCBIN(EVAL, EVALFILE);
#endif

NNUE nnue;
bool tbEnabled         = false;
i32 syzygyDepth        = 1;
i32 syzygyProbeLimit   = 32;
bool nodesAreSoftNodes = false;

// ****** MAIN ENTRY POINT, HANDLES UCI ******
int main(int argc, char* argv[]) {
    auto load_default_net = [&]([[maybe_unused]] bool warnMSVC = false) {
#if defined(_MSC_VER) && !defined(__clang__)
        nnue.loadNetwork(EVALFILE);
        if (warnMSVC)
            std::cerr << "WARNING: This file was compiled with MSVC, this means that an nnue was NOT embedded into the exe." << endl;
#else
        nnue = *reinterpret_cast<const NNUE*>(gEVALData);
#endif
    };

    load_default_net(true);

    Board board{};

    std::string command;
    std::vector<std::string> tokens;

    movegen::initialize_movegen_databases();
    search::fill_lmr_table();

    Searcher searcher;

    TBManager tbManager;

    const auto exists            = [&](const std::string& str, const std::string& sub) { return str.find(" " + sub + " ") != std::string::npos; };
    const auto getValueFollowing = [&](const std::string& str, const std::string& value, const auto& defaultValue) {
        std::istringstream ss(str);
        std::string token;
        while (ss >> token) {
            if (token == value) {
                ss >> token;
                return token;
            }
        }

        std::ostringstream defaultSS;
        defaultSS << defaultValue;
        return defaultSS.str();
    };


    // *********** ./Prelude <ARGS> ************
    if (argc > 1) {
        std::string arg1 = argv[1];
        if (arg1 == "bench")
            search::bench();
        else if (arg1 == "tune-config") {
#ifdef TUNE
            printTuneOB();
#endif
        }
        return 0;
    }

    // ************ UCI ************

    cout << "Prelude ready and awaiting commands" << endl;
    while (true) {
        std::getline(std::cin, command);
        Stopwatch<std::chrono::milliseconds> commandTime;
        if (command == "")
            continue;
        tokens = split(command, ' ');

        if (command == "uci") {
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
#ifdef TUNE
            printTuneUCI();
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

            searcher.mainData->presearchHashHistory.clear();

            const int moves_idx = find(tokens, "moves");
            if (moves_idx != -1) {
                for (int i = moves_idx + 1; i < tokens.size(); i++)
                    board = searcher.mainData->makePresearchMove(board, Move(board, tokens[i]));
            }
        }
        else if (tokens[0] == "go") {
            searcher.stop();
            searcher.TT.updateAge();

            usize depth = std::stoi(getValueFollowing(command, "depth", MAX_PLY));

            usize maxNodes  = std::stoi(getValueFollowing(command, "nodes", 0));
            usize softNodes = std::stoi(getValueFollowing(command, "softnodes", 0));

            usize mtime = std::stoi(getValueFollowing(command, "movetime", 0));
            usize wtime = std::stoi(getValueFollowing(command, "wtime", 0));
            usize btime = std::stoi(getValueFollowing(command, "btime", 0));

            usize winc = std::stoi(getValueFollowing(command, "winc", 0));
            usize binc = std::stoi(getValueFollowing(command, "binc", 0));

            usize mate = std::stoi(getValueFollowing(command, "mate", 0));

            if (nodesAreSoftNodes && maxNodes) {
                softNodes = maxNodes;
                maxNodes  = 0;
            }

            searcher.start(board, search::SearchParams(commandTime, depth, maxNodes, softNodes, mtime, wtime, btime, winc, binc, mate));
        }
        else if (tokens[0] == "setoption") {
            if (tokens[2] == "Threads")
                searcher.makeThreads(std::stoi(tokens[find(tokens, "value") + 1]));
            else if (tokens[2] == "Hash") {
                searcher.resizeTT(std::stoi(tokens[find(tokens, "value") + 1]));
            }
            else if (tokens[2] == "Move" && tokens[3] == "Overhead")
                MOVE_OVERHEAD = std::stoi(tokens[find(tokens, "value") + 1]);
            else if (tokens[2] == "EvalFile") {
                std::string value = tokens[find(tokens, "value") + 1];
                if (value == "internal")
                    load_default_net();
                else
                    nnue.loadNetwork(value);
            }
            else if (tokens[2] == "SyzygyPath")
                tb::setPath(mergeFromIndex(tokens, find(tokens, "value") + 1));
            else if (tokens[2] == "SyzygyProbeDepth")
                syzygyDepth = std::stoi(tokens[find(tokens, "value") + 1]);
            else if (tokens[2] == "SyzygyProbeLimit") {
                syzygyProbeLimit = std::stoi(tokens[find(tokens, "value") + 1]);
                tb::PIECES       = std::min(tb::PIECES, syzygyProbeLimit);
            }
            else if (tokens[2] == "UCI_Chess960")
                singularity_config.uci_chess960 = tokens[find(tokens, "value") + 1] == "true";
            else if (tokens[2] == "Softnodes")
                nodesAreSoftNodes = tokens[find(tokens, "value") + 1] == "true";
#ifdef TUNE
            else
                setTunable(tokens[2], std::stoi(tokens[find(tokens, "value") + 1]));
#endif
        }
        else if (command == "stop")
            searcher.stop();
        else if (command == "wait")
            searcher.waitUntilFinished();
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
            board = searcher.mainData->makePresearchMove(board, Move(board, tokens[1]));
        }
        else if (command == "bench")
            search::bench();
        else if (command == "debug.eval") {
            searcher.mainData->refresh(board);
            cout << "Raw eval: " << nnue.forwardPass(&board, searcher.mainData->accumulatorStack.top()) << endl;
            nnue.showBuckets(&board, searcher.mainData->accumulatorStack.top());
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
            cout << "Is draw: " << (searcher.mainData->isDraw(board, 0) ? "true" : "false") << endl;
        }
        else if (command == "debug.keyafter")
            cout << "Expected hash: 0x" << std::hex << std::uppercase << board.approximate_hash_after(Move(board, tokens[1])) << std::dec << endl;
        else if (command == "debug.probetb") {
            if (!tbEnabled)
                cout << "Tablebases are not enabled" << endl;
            else {
                MoveList rootMoves;
                cout << "TB probe root: " << static_cast<int>(tb::probeRoot(rootMoves, board, false)) << endl;
                cout << "TB probe: " << static_cast<int>(tb::probePos(board)) << endl;
            }
        }
        else {
            std::cerr << "Unknown command: " << command << endl;
        }
    }
    return 0;
}