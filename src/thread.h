#pragma once

#include <unordered_set>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <utility>
#include <vector>

#include "config.h"
#include "types.h"
#include "search.h"
#include "tunable.h"
#include "nnue.h"

namespace search {
    struct ThreadInfo {
        // History is indexed [stm][from][to]
        MultiArray<i32, 2, 64, 64> history;

        // Conthist is indexed [last stm][last pt][last to][stm][pt][to]
        MultiArray<ConthistSegment, 2, 6, 64> conthist;

        // Capthist is indexed [stm][pt][captured pt][to]
        MultiArray<i32, 2, 6, 7, 64> capthist;

        AccumulatorStack accumulator_stack;

        std::unordered_set<u64> presearch_hash_history;  // Used for moves made before search starts
        std::array<u64, MAX_PLY + 1> hash_history;       // Used as a stack during search (like accumulators)

        ThreadType type;

        TranspositionTable& tt;
        std::atomic<bool>& break_flag;

        std::atomic<u64> nodes;
        std::atomic<u64> tb_hits;
        usize seldepth;
        i32 min_root_score;
        i32 max_root_score;

        chess::MoveList root_moves;

        usize min_nmp_ply;

        ThreadInfo(ThreadType type, TranspositionTable& tt, std::atomic<bool>& break_flag);

        // Copy constructor
        ThreadInfo(const ThreadInfo& other);

        i64 get_quiet_history(chess::Board& b, SearchStack* ss, chess::Move m) const;

        void update_hist(chess::Color stm, chess::Move m, i32 bonus) {
            i32 clamped_bonus = std::clamp<i32>(bonus, -MAX_HISTORY, MAX_HISTORY);
            history[stm][m.from().sq][m.to().sq] += clamped_bonus - history[stm][m.from().sq][m.to().sq] * std::abs(clamped_bonus) / MAX_HISTORY;
        }

        i32 get_hist(chess::Color stm, chess::Move m) const {
            return history[stm][m.from().sq][m.to().sq];
        }

        void update_capthist(chess::Board& b, chess::Move m, i32 bonus) {
            i32 clamped_bonus = std::clamp<i32>(bonus, -MAX_HISTORY, MAX_HISTORY);
            i32& entry        = capthist[b.stm][b.read_sq(m.from())][b.read_sq(m.to())][m.to().sq];
            entry += clamped_bonus - entry * std::abs(clamped_bonus) / MAX_HISTORY;
        }

        i32 get_capthist(chess::Board& b, chess::Move m) const {
            traced_assert(b.pieces(b.stm).read_sq(m.from()));
            return capthist[b.stm][b.read_sq(m.from())][b.read_sq(m.to())][m.to().sq];
        }

        ConthistSegment* get_conthist_segment(chess::Board& b, chess::Move m) {
            return &conthist[b.stm][b.read_sq(m.from())][m.to().sq];
        }

        void update_conthist(SearchStack* ss, chess::Board& b, chess::Move m, i32 bonus);

        i32 get_conthist(ConthistSegment* c, chess::Board& b, chess::Move m) const {
            traced_assert(c != nullptr);
            return (*c)[b.stm][b.read_sq(m.from())][m.to().sq];
        }

        chess::Board make_presearch_move(const chess::Board& board, chess::Move m);

        std::pair<chess::Board, ThreadStackManager> make_move(const chess::Board& board, chess::Move m, SearchStack* ss);

        bool can_null_move(const chess::Board& board, const SearchStack* ss) const;
        std::pair<chess::Board, ThreadStackManager> make_null_move(const chess::Board& board, SearchStack* ss);

        bool is_draw(chess::Board& b, usize ply);

        void refresh(const chess::Board& b);
        i32 eval(const chess::Board& b);

        void reset();
    };

    struct ThreadStackManager {
        ThreadInfo& this_thread;

        explicit ThreadStackManager(ThreadInfo& this_thread) :
            this_thread(this_thread) {
        }

        ThreadStackManager(const ThreadStackManager& other) = delete;

        ~ThreadStackManager() {
            this_thread.accumulator_stack.Pop();
        }
    };
}