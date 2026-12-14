#pragma once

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
    TranspositionTable TT;
    std::atomic<bool> stopFlag;
    Stopwatch<std::chrono::milliseconds> time;
    std::unique_ptr<search::ThreadInfo> mainData = std::make_unique<search::ThreadInfo>(search::ThreadType::MAIN, TT, stopFlag);
    std::thread mainThread;

    std::vector<search::ThreadInfo> workerData;
    std::vector<std::thread> workers;

    Searcher() {
        TT.clear();
        stopFlag.store(true);
        time.reset();
        mainData->reset();
    }

    void start(chess::Board& board, search::SearchParams sp);
    void stop();
    void waitUntilFinished() const;

    void makeThreads(int threads);

    void resizeTT(const usize size) {
        TT.reserve(size);
        TT.clear(workerData.size() + 1);
    }

    void reset() {
        TT.clear();
        mainData->reset();
        for (search::ThreadInfo& w : workerData)
            w.reset();
    }

    std::string searchReport(chess::Board& board, usize depth, i32 score, PvList& pv);
};