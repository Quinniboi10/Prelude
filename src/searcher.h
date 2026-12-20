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
    std::unique_ptr<search::ThreadInfo> main_data = std::make_unique<search::ThreadInfo>(search::ThreadType::MAIN, tt, stop_flag);
    std::thread main_thread;

    std::vector<search::ThreadInfo> worker_data;
    std::vector<std::thread> workers;

    PreludeStatus last_status;

    Searcher() {
        tt.clear();
        stop_flag.store(true);
        time.reset();
        main_data->reset();
    }

    void start(chess::Board& board, search::SearchParams sp);
    void stop();
    void wait_until_finished() const;

    void make_threads(int threads);

    void resize_tt(const usize size) {
        tt.reserve(size);
        tt.clear(worker_data.size() + 1);
    }

    void reset() {
        tt.clear();
        main_data->reset();
        for (search::ThreadInfo& w : worker_data)
            w.reset();
    }

    void update_status(const chess::Board& board, usize depth, i32 score, const PVList& pv);

    std::string report_uci(const chess::Board& board) const;
    std::string report_pretty(const chess::Board& board) const;
};