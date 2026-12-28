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
#include "tunable.h"
#include "nnue.h"
#include "pvlist.h"
#include "ttable.h"

namespace search {
    struct ThreadStackManager;

    enum ThreadType {
        MAIN      = 1,
        SECONDARY = 0
    };

    template<i32 MAX_VALUE>
    struct HistoryEntry {
        i32 value;

        HistoryEntry() :
            value(DEFAULT_HISTORY_VALUE) {
        }
        HistoryEntry(const i32 v) :
            value(v) {
        }

        operator i32() const {
            return value;
        }

        void update(const i32 bonus) {
            const i32 clamped_bonus = std::clamp<i32>(bonus, -MAX_VALUE, MAX_VALUE);
            value += clamped_bonus - value * abs(clamped_bonus) / MAX_VALUE;
        }
    };

    using ConthistSegment = MultiArray<HistoryEntry<MAX_HISTORY>, 2, 6, 64>;

    struct SearchStack {
        PVList pv;
        i64 history_score;
        i32 reduction;
        ConthistSegment* conthist;
        chess::Move excluded;
        i16 static_eval;
        bool from_null;
    };

    struct ThreadInfo {
        // History is indexed [stm][from][to]
        MultiArray<HistoryEntry<MAX_HISTORY>, 2, 64, 64> history;

        // Conthist is indexed [last stm][last pt][last to][stm][pt][to]
        MultiArray<ConthistSegment, 2, 6, 64> conthist;

        // Capthist is indexed [stm][pt][captured pt][to]
        MultiArray<HistoryEntry<MAX_HISTORY>, 2, 6, 7, 64> capthist;

        // Pawn correction history indexed [stm][pawn key % size]
        MultiArray<HistoryEntry<MAX_CORRHIST>, 2, CORRHIST_SIZE> pawn_corrhist;

        // Nonpawn correction history indexed [stm][nonpawn key % size]
        MultiArray<HistoryEntry<MAX_CORRHIST>, 2, CORRHIST_SIZE> nonpawn_corrhist;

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
            history[stm][m.from().sq][m.to().sq].update(bonus);
        }

        i32 get_hist(chess::Color stm, chess::Move m) const {
            return history[stm][m.from().sq][m.to().sq];
        }

        void update_capthist(chess::Board& b, chess::Move m, i32 bonus) {
            capthist[b.stm][b.read_sq(m.from())][b.read_sq(m.to())][m.to().sq].update(bonus);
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

        void update_corrhists(const chess::Board& b, i32 depth, i32 best_score, i32 static_eval);

        i32 corrected_eval(const chess::Board& b);

        chess::Board make_presearch_move(const chess::Board& board, chess::Move m);

        std::pair<chess::Board, ThreadStackManager> make_move(const chess::Board& board, chess::Move m, SearchStack* ss);

        bool can_null_move(const chess::Board& board, const SearchStack* ss) const;
        std::pair<chess::Board, ThreadStackManager> make_null_move(const chess::Board& board, SearchStack* ss);

        bool is_draw(chess::Board& b, usize ply);

        void refresh(const chess::Board& b);
        i32 eval(const chess::Board& b);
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