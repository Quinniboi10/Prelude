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
        PVList pv;
        i64 history_score;
        i32 reduction;
        ConthistSegment* conthist;
        chess::Move excluded;
        i16 static_eval;
        bool from_null;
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
        u64 soft_nodes;
        u64 mtime;
        u64 wtime;
        u64 btime;
        u64 winc;
        u64 binc;
        usize mate;

        SearchParams(Stopwatch<std::chrono::milliseconds> time, usize depth, u64 nodes, u64 soft_nodes, u64 mtime, u64 wtime, u64 btime, u64 winc, u64 binc, usize mate) :
            time(time),
            depth(depth),
            nodes(nodes),
            soft_nodes(soft_nodes),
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
        u64 max_nodes;
        i64 search_time;

        SearchLimit(auto& time, auto search_time, auto max_nodes) :
            time(time),
            max_nodes(max_nodes),
            search_time(search_time) {
        }

        bool out_of_nodes(u64 nodes) {
            return nodes >= max_nodes && max_nodes > 0;
        }

        bool out_of_time() {
            if (search_time == 0)
                return false;
            return static_cast<i64>(time.elapsed()) >= search_time;
        }
    };

    constexpr i32 MATE_SCORE       = 32767;
    constexpr i32 MATE_IN_MAX_PLY  = MATE_SCORE - MAX_PLY;
    constexpr i32 MATED_IN_MAX_PLY = -MATE_SCORE + static_cast<i32>(MAX_PLY);

    constexpr i32 TB_MATE_SCORE       = std::min(30000, MATE_IN_MAX_PLY - 1);
    constexpr i32 TB_MATE_IN_MAX_PLY  = TB_MATE_SCORE - MAX_PLY;
    constexpr i32 TB_MATED_IN_MAX_PLY = -TB_MATE_SCORE + static_cast<i32>(MAX_PLY);

    inline bool is_win(i32 score) {
        return score >= TB_MATE_IN_MAX_PLY;
    }
    inline bool is_loss(i32 score) {
        return score <= TB_MATED_IN_MAX_PLY;
    }
    inline bool is_decisive(i32 score) {
        return is_win(score) || is_loss(score);
    }
    inline bool is_tb_score(i32 score) {
        return is_decisive(score) && std::abs(score) <= TB_MATE_SCORE;
    }

    MoveEvaluation iterative_deepening(chess::Board board, ThreadInfo& this_thread, SearchParams sp, Searcher* searcher = nullptr);

    void bench();

    void fill_lmr_table();
}