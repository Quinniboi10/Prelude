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
    time               = sp.time;
    main_data->nodes   = 0;
    main_data->tb_hits = 0;
    main_thread        = std::thread(search::iterative_deepening, board, std::ref(*main_data), sp, this);

    for (auto& i : worker_data) {
        i.nodes                  = 0;
        i.tb_hits                = 0;
        i.presearch_hash_history = main_data->presearch_hash_history;
        workers.emplace_back(search::iterative_deepening, board, std::ref(i), sp, nullptr);
    }
}

void Searcher::stop() {
    stop_flag.store(true, std::memory_order_relaxed);

    if (main_thread.joinable())
        main_thread.join();

    if (!workers.empty())
        for (std::thread& t : workers)
            if (t.joinable())
                t.join();

    workers.clear();
}

void Searcher::wait_until_finished() const {
    while (!stop_flag.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
}

void Searcher::make_threads(int threads) {
    threads -= 1;

    stop();
    worker_data.clear();

    for (int i = 0; i < threads; i++)
        worker_data.emplace_back(search::ThreadType::SECONDARY, tt, stop_flag);
}

std::string Searcher::search_report(Board& board, usize depth, i32 score, PVList& pv) {
    std::ostringstream ans;

    u64 nodes = main_data->nodes;
    for (search::ThreadInfo& t : worker_data)
        nodes += t.nodes;

    u64 tb_hits = main_data->tb_hits;
    for (search::ThreadInfo& t : worker_data)
        nodes += t.tb_hits;

    score = std::clamp(score, main_data->min_root_score, main_data->max_root_score);

#ifndef NDEBUG
    if (search::is_tb_score(score)) {
        if (search::is_win(score))
            cout << "info string TB win found in " << search::TB_MATE_SCORE - score << " ply" << endl;
        else if (search::is_loss(score))
            cout << "info string TB loss found in " << search::TB_MATE_SCORE + score << " ply" << endl;
    }
#endif

    ans << "info depth " << depth << " seldepth " << main_data->seldepth << " time " << time.elapsed() << " hashfull " << tt.hashfull() << " nodes " << nodes;
    if (time.elapsed() > 0)
        ans << " nps " << nodes * 1000 / time.elapsed();
    if (tb_enabled)
        ans << " tbhits " << tb_hits;

    ans << " score ";
    // Don't report mate scores if it's from the TB
    if (search::is_decisive(score) && !search::is_tb_score(score)) {
        ans << "mate ";
        ans << ((score < 0) ? "-" : "") << (search::MATE_SCORE - std::abs(score)) / 2 + 1;
    }
    else
        ans << "cp " << (search::is_tb_score(score) ? score : scale_eval(score, board));

    ans << " pv";
    for (Move m : pv)
        ans << " " << m.str();

    return ans.str();
}