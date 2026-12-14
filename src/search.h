#pragma once

#include "config.h"
#include "ttable.h"
#include "pvlist.h"
#include "stopwatch.h"

#include "../external/singularity/src/multiarray.h"
#include "../external/singularity/src/board.h"
#include "../external/singularity/src/move.h"

#include <chrono>
#include <cstdlib>
#include <thread>
#include <algorithm>

struct Searcher;

struct MoveEvaluation {
    chess::Move move;
    i16 eval;

    MoveEvaluation(chess::Move move, i16 eval) {
        this->move = move;
        this->eval = eval;
    }
};

namespace search {
    struct ThreadInfo;
    struct ThreadStackManager;
    using ConthistSegment = MultiArray<i32, 2, 6, 64>;

    struct SearchStack {
        PvList pv;
        i64 historyScore;
        i32 reduction;
        ConthistSegment* conthist;
        chess::Move excluded;
        i16 staticEval;
        bool fromNull;
    };
    enum ThreadType {
        MAIN      = 1,
        SECONDARY = 0
    };
    enum NodeType {
        NONPV,
        PV
    };

    struct SearchParams {
        Stopwatch<std::chrono::milliseconds> time;

        usize depth;
        u64 nodes;
        u64 softNodes;
        u64 mtime;
        u64 wtime;
        u64 btime;
        u64 winc;
        u64 binc;
        usize mate;

        SearchParams(Stopwatch<std::chrono::milliseconds> time, usize depth, u64 nodes, u64 softNodes, u64 mtime, u64 wtime, u64 btime, u64 winc, u64 binc, usize mate) :
            time(time),
            depth(depth),
            nodes(nodes),
            softNodes(softNodes),
            mtime(mtime),
            wtime(wtime),
            btime(btime),
            winc(winc),
            binc(binc),
            mate(mate) {
        }
    };

    struct SearchLimit {
        Stopwatch<std::chrono::milliseconds>& time;
        u64 maxNodes;
        i64 searchTime;

        SearchLimit(auto& time, auto searchTime, auto maxNodes) :
            time(time),
            maxNodes(maxNodes),
            searchTime(searchTime) {
        }

        bool outOfNodes(u64 nodes) {
            return nodes >= maxNodes && maxNodes > 0;
        }

        bool outOfTime() {
            if (searchTime == 0)
                return false;
            return static_cast<i64>(time.elapsed()) >= searchTime;
        }
    };

    constexpr i32 MATE_SCORE       = 32767;
    constexpr i32 MATE_IN_MAX_PLY  = MATE_SCORE - MAX_PLY;
    constexpr i32 MATED_IN_MAX_PLY = -MATE_SCORE + static_cast<i32>(MAX_PLY);

    constexpr i32 TB_MATE_SCORE       = std::min(30000, MATE_IN_MAX_PLY - 1);
    constexpr i32 TB_MATE_IN_MAX_PLY  = TB_MATE_SCORE - MAX_PLY;
    constexpr i32 TB_MATED_IN_MAX_PLY = -TB_MATE_SCORE + static_cast<i32>(MAX_PLY);

    inline bool isWin(i32 score) {
        return score >= TB_MATE_IN_MAX_PLY;
    }
    inline bool isLoss(i32 score) {
        return score <= TB_MATED_IN_MAX_PLY;
    }
    inline bool isDecisive(i32 score) {
        return isWin(score) || isLoss(score);
    }
    inline bool isTBScore(i32 score) {
        return isDecisive(score) && std::abs(score) <= TB_MATE_SCORE;
    }

    MoveEvaluation iterativeDeepening(chess::Board board, ThreadInfo& thisThread, SearchParams sp, Searcher* searcher = nullptr);

    void bench();

    void fill_lmr_table();
}