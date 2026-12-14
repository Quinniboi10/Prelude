#include "searcher.h"
#include "search.h"
#include "globals.h"
#include "wdl.h"

#include <atomic>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <algorithm>

using namespace chess;
using std::endl;
using std::cout;

void Searcher::start(Board& board, search::SearchParams sp) {
    time             = sp.time;
    mainData->nodes  = 0;
    mainData->tbHits = 0;
    mainThread       = std::thread(search::iterativeDeepening, board, std::ref(*mainData), sp, this);

    for (auto& i : workerData) {
        i.nodes                = 0;
        i.tbHits               = 0;
        i.presearchHashHistory = mainData->presearchHashHistory;
        workers.emplace_back(search::iterativeDeepening, board, std::ref(i), sp, nullptr);
    }
}

void Searcher::stop() {
    stopFlag.store(true, std::memory_order_relaxed);

    if (mainThread.joinable())
        mainThread.join();

    if (!workers.empty())
        for (std::thread& t : workers)
            if (t.joinable())
                t.join();

    workers.clear();
}

void Searcher::waitUntilFinished() const {
    while (!stopFlag.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
}

void Searcher::makeThreads(int threads) {
    threads -= 1;

    stop();
    workerData.clear();

    for (int i = 0; i < threads; i++)
        workerData.emplace_back(search::ThreadType::SECONDARY, TT, stopFlag);
}

std::string Searcher::searchReport(Board& board, usize depth, i32 score, PvList& pv) {
    std::ostringstream ans;

    u64 nodes = mainData->nodes;
    for (search::ThreadInfo& t : workerData)
        nodes += t.nodes;

    u64 tbHits = mainData->tbHits;
    for (search::ThreadInfo& t : workerData)
        nodes += t.tbHits;

    score = std::clamp(score, mainData->minRootScore, mainData->maxRootScore);

#ifndef NDEBUG
    if (search::isTBScore(score)) {
        if (search::isWin(score))
            cout << "info string TB win found in " << search::TB_MATE_SCORE - score << " ply" << endl;
        else if (search::isLoss(score))
            cout << "info string TB loss found in " << search::TB_MATE_SCORE + score << " ply" << endl;
    }
#endif

    ans << "info depth " << depth << " seldepth " << mainData->seldepth << " time " << time.elapsed() << " hashfull " << TT.hashfull() << " nodes " << nodes;
    if (time.elapsed() > 0)
        ans << " nps " << nodes * 1000 / time.elapsed();
    if (tbEnabled)
        ans << " tbhits " << tbHits;

    ans << " score ";
    // Don't report mate scores if it's from the TB
    if (search::isDecisive(score) && !search::isTBScore(score)) {
        ans << "mate ";
        ans << ((score < 0) ? "-" : "") << (search::MATE_SCORE - std::abs(score)) / 2 + 1;
    }
    else
        ans << "cp " << (search::isTBScore(score) ? score : scale_eval(score, board));

    ans << " pv";
    for (Move m : pv)
        ans << " " << m.str();

    return ans.str();
}