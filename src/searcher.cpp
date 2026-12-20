#include "searcher.h"
#include "search.h"
#include "status.h"
#include "cursor.h"
#include "util.h"
#include "wdl.h"

#include <atomic>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <algorithm>

#include "../external/fmt/fmt/format.h"
#include "../external/fmt/fmt/color.h"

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

void Searcher::update_status(const chess::Board& board, usize depth, i32 score, const PVList& pv) {
    u64 nodes = main_data->nodes;
    for (const search::ThreadInfo& t : worker_data)
        nodes += t.nodes;

    u64 tb_hits = main_data->tb_hits;
    for (const search::ThreadInfo& t : worker_data)
        nodes += t.tb_hits;

    u64 nps = time.elapsed() > 0 ? nodes * 1000 / time.elapsed() : nodes;

    usize seldepth = main_data->seldepth;
    for (const search::ThreadInfo& t : worker_data)
        seldepth = std::max<usize>(seldepth, t.seldepth);

#ifndef NDEBUG
    if (search::is_tb_score(score)) {
        if (search::is_win(score))
            cout << "info string TB win found in " << search::TB_MATE_SCORE - score << " ply" << endl;
        else if (search::is_loss(score))
            cout << "info string TB loss found in " << search::TB_MATE_SCORE + score << " ply" << endl;
    }
#endif

    this->last_status = PreludeStatus{
        pv,
        this->time.elapsed(),
        tb_hits,
        nodes,
        nps,
        depth,
        this->main_data->seldepth,
        this->tt.hashfull(),
        score,
        !this->stop_flag.load(std::memory_order_relaxed),
    };
}

std::string Searcher::report_uci(const Board& board) const {
    std::ostringstream ans;

    ans << "info depth " << this->last_status.depth << " seldepth " << this->last_status.seldepth << " time " << this->last_status.time_ms << " hashfull " << this->last_status.hashfull << " nodes "
        << this->last_status.nodes << " nps " << this->last_status.nps << " tbhits " << this->last_status.tb_hits;

    const i32 score = this->last_status.score;

    ans << " score ";
    // Don't report mate scores if it's from the TB
    if (search::is_decisive(score) && !search::is_tb_score(score)) {
        ans << "mate ";
        ans << ((score < 0) ? "-" : "") << (search::MATE_SCORE - std::abs(score)) / 2 + 1;
    }
    else
        ans << "cp " << (search::is_tb_score(score) ? score : scale_eval(score, board));

    ans << " pv";
    for (const Move m : this->last_status.pv)
        ans << " " << m.str();

    return ans.str();
}

std::string Searcher::report_pretty(const Board& board) const {
    std::ostringstream ans;

    cursor::cache(ans);
    cursor::home(ans);
    ans << board << endl;  // TODO: display best move (singularity change)
    cursor::load(ans);

    // Depth
    ans << fmt::format(fmt::fg(fmt::color::light_gray) | fmt::emphasis::bold, " {:<7} ", fmt::format("{}/{}", this->last_status.depth, this->last_status.seldepth));

    // Time
    ans << fmt::format(fmt::fg(fmt::color::gray), "{:>8}    ", format_time(this->last_status.time_ms));

    // Nodes
    ans << fmt::format(fmt::fg(fmt::color::gray), "{:>14}    ", fmt::format("{} nodes", suffix_num(this->last_status.nodes)));

    // Speed
    ans << fmt::format(fmt::fg(fmt::color::gray), "{:>13}    ", fmt::format("{} knps", format_num(this->last_status.nps / 1000)));

    // TT
    ans << fmt::format(fmt::fg(fmt::rgb(105, 200, 215)), "TT: ");
    ans << fmt::format(fmt::fg(fmt::color::gray), "{:>6}    ", fmt::format("{:.1f}%", this->last_status.hashfull / 10.0));

    // WDL
    const auto [w, d, l] = get_wdl(board, this->last_status.score);
    ans << fmt::format(fmt::fg(fmt::rgb(105, 215, 105)), "W: ");
    ans << fmt::format(fmt::fg(fmt::color::gray), "{:>6}    ", fmt::format("{:.1f}%", w / 10.0));
    ans << fmt::format(fmt::fg(fmt::rgb(155, 155, 155)), "D: ");
    ans << fmt::format(fmt::fg(fmt::color::gray), "{:>6}    ", fmt::format("{:.1f}%", d / 10.0));
    ans << fmt::format(fmt::fg(fmt::rgb(215, 105, 105)), "L: ");
    ans << fmt::format(fmt::fg(fmt::color::gray), "{:>6}    ", fmt::format("{:.1f}%", l / 10.0));

    // Score
    ans << fmt::format(fmt::fg(fmt::color::gray), "{:>12}    ", get_colored_score(scale_eval(this->last_status.score, board)));

    // PV
    ans << fmt::format("{}", get_pretty_pv(this->last_status.pv));

    return ans.str();
}
