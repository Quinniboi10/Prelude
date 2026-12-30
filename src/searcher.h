#pragma once

#include "status.h"
#include "ttable.h"
#include "search.h"
#include "thread.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <vector>
#include <thread>

struct Searcher {
    TranspositionTable tt;
    std::atomic<bool> stop_flag;
    Stopwatch<std::chrono::milliseconds> time;

    std::vector<search::ThreadData> search_data;
    std::vector<std::thread> workers;

    PreludeStatus last_status;

    Searcher() {
        tt.clear();
        stop_flag.store(true);
        time.reset();

        make_threads(1);
    }

    search::ThreadData& main_data() {
        traced_assert(search_data.size() > 0);
        return search_data[0];
    }

    void start(const chess::Board& board, search::SearchParams sp);
    void stop();
    void wait_until_finished() const;

    void make_threads(int threads);

    void resize_tt(const usize size) {
        tt.reserve(size);
        tt.clear(search_data.size());
    }

    void reset() {
        tt.clear();
        const int n_threads = this->search_data.size();
        make_threads(1);          // Kill all workers
        make_threads(n_threads);  // Restart the workers
    }

    void update_status(const chess::Board& board, usize depth, i32 score, const PVList& pv);

    std::string report_uci(const chess::Board& board) const;
    std::string report_pretty(const chess::Board& board) const;
};