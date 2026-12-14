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
#include "accumulator.h"

namespace search {
    struct ThreadInfo {
        // History is indexed [stm][from][to]
        MultiArray<i32, 2, 64, 64> history;

        // Conthist is indexed [last stm][last pt][last to][stm][pt][to]
        MultiArray<ConthistSegment, 2, 6, 64> conthist;

        // Capthist is indexed [stm][pt][captured pt][to]
        MultiArray<i32, 2, 6, 7, 64> capthist;

        Stack<AccumulatorPair, MAX_PLY + 1> accumulatorStack;

        std::unordered_set<u64> presearchHashHistory;  // Used for moves made before search starts
        std::array<u64, MAX_PLY + 1> hashHistory;      // Used as a stack during search (like accumulators)

        ThreadType type;

        TranspositionTable& TT;
        std::atomic<bool>& breakFlag;

        std::atomic<u64> nodes;
        std::atomic<u64> tbHits;
        usize seldepth;
        i32 minRootScore;
        i32 maxRootScore;

        chess::MoveList rootMoves;

        usize minNmpPly;

        ThreadInfo(ThreadType type, TranspositionTable& TT, std::atomic<bool>& breakFlag);

        // Copy constructor
        ThreadInfo(const ThreadInfo& other);

        i64 getQuietHistory(chess::Board& b, SearchStack* ss, chess::Move m) const;

        void updateHist(chess::Color stm, chess::Move m, i32 bonus) {
            i32 clampedBonus = std::clamp<i32>(bonus, -MAX_HISTORY, MAX_HISTORY);
            history[stm][m.from().sq][m.to().sq] += clampedBonus - history[stm][m.from().sq][m.to().sq] * std::abs(clampedBonus) / MAX_HISTORY;
        }

        i32 getHist(chess::Color stm, chess::Move m) const {
            return history[stm][m.from().sq][m.to().sq];
        }

        void updateCapthist(chess::Board& b, chess::Move m, i32 bonus) {
            i32 clampedBonus = std::clamp<i32>(bonus, -MAX_HISTORY, MAX_HISTORY);
            i32& entry       = capthist[b.stm][b.read_sq(m.from())][b.read_sq(m.to())][m.to().sq];
            entry += clampedBonus - entry * std::abs(clampedBonus) / MAX_HISTORY;
        }

        i32 getCapthist(chess::Board& b, chess::Move m) const {
            traced_assert(b.pieces(b.stm).read_sq(m.from()));
            return capthist[b.stm][b.read_sq(m.from())][b.read_sq(m.to())][m.to().sq];
        }

        ConthistSegment* getConthistSegment(chess::Board& b, chess::Move m) {
            return &conthist[b.stm][b.read_sq(m.from())][m.to().sq];
        }

        void updateConthist(SearchStack* ss, chess::Board& b, chess::Move m, i32 bonus);

        i32 getConthist(ConthistSegment* c, chess::Board& b, chess::Move m) const {
            traced_assert(c != nullptr);
            return (*c)[b.stm][b.read_sq(m.from())][m.to().sq];
        }

        chess::Board makePresearchMove(const chess::Board& board, chess::Move m);

        std::pair<chess::Board, ThreadStackManager> makeMove(const chess::Board& board, chess::Move m, SearchStack* ss);

        bool canNullMove(const chess::Board& board, const SearchStack* ss) const;
        std::pair<chess::Board, ThreadStackManager> makeNullMove(const chess::Board& board, SearchStack* ss);

        bool isDraw(chess::Board& b, usize ply);

        void refresh(chess::Board& b);

        void reset();
    };

    struct ThreadStackManager {
        ThreadInfo& thisThread;

        explicit ThreadStackManager(ThreadInfo& thisThread) :
            thisThread(thisThread) {
        }

        ThreadStackManager(const ThreadStackManager& other) = delete;

        ~ThreadStackManager() {
            thisThread.accumulatorStack.pop();
        }
    };
}