#include "search.h"
#include "nnue.h"
#include "tb.h"
#include "config.h"
#include "cursor.h"
#include "thread.h"
#include "searcher.h"
#include "constants.h"
#include "movepicker.h"
#include "tunable.h"
#include "util.h"

#include "../external/singularity/src/movegen.h"
#include "../external/singularity/src/utils.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <cmath>
#include <utility>

using namespace chess;
using std::cerr;
using std::endl;
using std::cout;

namespace search {
    // LMR coefficients use their own scale. Round only after combining the modifiers.
    constexpr i32 LMR_SCALE = 1024;
    MultiArray<int, 2, MAX_PLY + 1, 219> lmr_table;
    void fill_lmr_table() {
        for (int is_quiet = 0; is_quiet <= 1; is_quiet++)
            for (usize depth = 0; depth <= MAX_PLY; depth++)
                for (int moves_seen = 0; moves_seen <= 218; moves_seen++) {
                    // Calculate reduction factor for late move reduction
                    // Based on Weiss's formulas
                    int& depth_reduction = lmr_table[is_quiet][depth][moves_seen];
                    if (depth == 0 || moves_seen == 0) {
                        depth_reduction = 0;
                        continue;
                    }
                    const double log_product = std::log(depth) * std::log(moves_seen);
                    if (is_quiet)
                        depth_reduction = LMR_QUIET_CONST + LMR_SCALE * log_product / LMR_QUIET_DIVISOR;
                    else
                        depth_reduction = LMR_NOISY_CONST + LMR_SCALE * log_product / (static_cast<double>(LMR_NOISY_DIVISOR) / LMR_SCALE);
                }
    }

    // Quiesence search
    template<NodeType is_pv>
    i16 qsearch(Board& board, usize ply, int alpha, int beta, SearchStack* ss, ThreadInfo& this_thread, SearchLimit& sl) {
        if (ply > this_thread.seldepth)
            this_thread.seldepth = ply;

        Transposition* tt_entry = this_thread.tt.get_entry(board.hash);

        if (!is_pv && tt_entry->hash() == board.hash
            && (tt_entry->flag() == EXACT                                          // Exact score
                || (tt_entry->flag() == BETA_CUTOFF && tt_entry->score() >= beta)  // Lower bound, fail high
                || (tt_entry->flag() == FAIL_LOW && tt_entry->score() <= alpha)    // Upper bound, fail low
            )) {
            return tt_entry->score();
        }

        int static_eval = this_thread.eval(board);
        if (ply >= MAX_PLY)
            return static_eval;
        if constexpr (is_pv)
            ss->pv.length = 0;

        int best_score = static_eval;

        if (best_score >= beta)
            return best_score;
        if (alpha < best_score)
            alpha = best_score;

        i32 futility_score = best_score + QS_FUTILITY_MARGIN;
        Move best_move     = Move::null();
        TTFlag tt_flag     = FAIL_LOW;

        MovePicker<movegen::NOISY> picker(board, this_thread, tt_entry);
        while (picker.has_next()) {
            if (this_thread.break_flag.load(std::memory_order_relaxed))
                return best_score;
            if (sl.out_of_nodes(this_thread.nodes)) {
                this_thread.break_flag.store(true, std::memory_order_relaxed);
                return best_score;
            }
            if (this_thread.nodes % 2048 == 0 && sl.out_of_time()) {
                this_thread.break_flag.store(true, std::memory_order_relaxed);
                return best_score;
            }

            const Move m = picker.get_next();

            // Skip all negative trades
            if (!see(board, m, 0))
                continue;

            if (!board.in_check() && board.is_capture(m) && futility_score <= alpha && !see(board, m, 1)) {
                best_score = std::max(best_score, futility_score);
                continue;
            }

            auto [test_board, _] = this_thread.make_move(board, m, ss);
            this_thread.nodes++;

            i16 score = -qsearch<is_pv>(test_board, ply + 1, -beta, -alpha, ss + 1, this_thread, sl);

            if (score > best_score) {
                best_score = score;
                if (score > alpha) {
                    tt_flag   = EXACT;
                    best_move = m;
                    alpha     = score;
                    if constexpr (is_pv)
                        ss->pv.update(m, (ss + 1)->pv);
                }
            }
            if (score >= beta) {
                tt_flag = BETA_CUTOFF;
                break;
            }
        }

        Transposition new_entry = Transposition(board.hash, 0, tt_flag == FAIL_LOW ? tt_entry->move() : best_move, tt_flag, best_score, is_pv);

        if (this_thread.tt.should_replace(*tt_entry, new_entry))
            this_thread.tt.set_entry(board.hash, new_entry);

        return best_score;
    }

    // Main search
    template<NodeType is_pv>
    i32 search(Board& board, i32 depth, usize ply, int alpha, int beta, SearchStack* ss, ThreadInfo& this_thread, SearchLimit& sl) {
        const i32 max_depth = static_cast<i32>(MAX_PLY - ply) * ONE_PLY;
        depth               = std::min(depth, max_depth);
        if constexpr (is_pv)
            ss->pv.length = 0;
        if (ply > this_thread.seldepth)
            this_thread.seldepth = ply;
        this_thread.hash_history[ply] = board.hash;
        if (this_thread.is_draw(board, ply) && ply > 0)
            return 0;
        if (depth <= 0)
            return qsearch<is_pv>(board, ply, alpha, beta, ss, this_thread, sl);

        // Mate distance pruning
        if (ply > 0) {
            alpha = std::max(alpha, static_cast<int>(-MATE_SCORE + ply));
            beta  = std::min(beta, static_cast<int>(MATE_SCORE - ply - 1));

            if (alpha >= beta)
                return alpha;
        }

        Transposition* tt_entry = this_thread.tt.get_entry(board.hash);
        bool tt_hit             = ss->excluded.is_null() && tt_entry->hash() == board.hash;

        // TT cutoffs
        if (!is_pv && tt_hit && tt_entry->fractional_depth() >= depth
            && (tt_entry->flag() == EXACT                                          // Exact score
                || (tt_entry->flag() == BETA_CUTOFF && tt_entry->score() >= beta)  // Lower bound, fail high
                || (tt_entry->flag() == FAIL_LOW && tt_entry->score() <= alpha)    // Upper bound, fail low
            )) {
            const i32& tt_score = tt_entry->score();
            if (is_loss(tt_score))
                return tt_score + ply;
            else if (is_win(tt_score))
                return tt_score - ply;
            return tt_score;
        }

        // Probe Syzygy tables
        int syzygy_min_score = -MATE_SCORE;
        int syzygy_max_score = MATE_SCORE;
        if (prelude_config.tb_enabled && ply > 0 && ss->excluded.is_null() && board.pieces().popcount() <= tb::pieces && depth / ONE_PLY >= prelude_config.syzygy_depth && board.halfmove_clock == 0
            && !board.can_castle(board.stm) && !board.can_castle(~board.stm)) {
            const TableProbe result = tb::probe_pos(board);
            if (result != TableProbe::FAILED) {
                this_thread.tb_hits++;
                i32 score;
                TTFlag flag;

                if (result == TableProbe::WIN) {
                    score = TB_MATE_SCORE - ply;
                    flag  = BETA_CUTOFF;
                }
                else if (result == TableProbe::LOSS) {
                    score = -TB_MATE_SCORE + ply;
                    flag  = FAIL_LOW;
                }
                else {
                    score = 0;
                    flag  = EXACT;
                }

                if (flag == EXACT || flag == FAIL_LOW && score <= alpha || flag == BETA_CUTOFF && score >= beta) {
                    // Save updated TT entry and return
                    *tt_entry = Transposition(board.hash, depth, Move::null(), flag, score, is_pv);
                    return score;
                }

                if constexpr (is_pv) {
                    if (flag == FAIL_LOW)
                        syzygy_max_score = score;
                    else if (flag == BETA_CUTOFF) {
                        syzygy_min_score = score;
                        // We can safely try to raise alpha if we have a lower bound score
                        alpha = std::max(alpha, syzygy_min_score);
                    }
                }
            }
        }

        // Internal iterative reductions
        if (ss->excluded.is_null() && (tt_entry->hash() != board.hash || tt_entry->move().is_null()) && depth > IIR_MIN_DEPTH)
            depth -= IIR_REDUCTION;

        ss->conthist    = nullptr;
        ss->static_eval = this_thread.corrected_eval(board);

        bool improving     = (ss - 2)->static_eval < ss->static_eval;
        bool opp_worsening = (ss - 1)->static_eval > -ss->static_eval;

        if ((ss - 1)->reduction >= OPP_BETTER_MIN_REDUCTION && !opp_worsening)
            depth = std::min(depth + OPP_BETTER_UNREDUCTION, max_depth);

        if (!is_pv && ply > 0 && !board.in_check() && ss->excluded.is_null()) {
            // Reverse futility pruning
            int rfp_margin = RFP_DEPTH_SCALAR * (depth - improving * ONE_PLY) / ONE_PLY;
            if (ss->static_eval - rfp_margin >= beta && depth < RFP_MAX_DEPTH)
                return ss->static_eval;

            // Razoring
            if (depth < RAZORING_DEPTH && ss->static_eval + RAZORING_DEPTH_SCALAR * depth / ONE_PLY < alpha)
                return ss->static_eval;

            // Null move pruning
            if (this_thread.can_null_move(board, ss) && ss->static_eval >= beta && ply >= this_thread.min_nmp_ply) {
                // Keep the eval and depth bonuses in whole plies.
                const i32 extra_plies = std::min(2, (ss->static_eval - beta) / NMP_EVAL_DIVISOR) + depth / NMP_DEPTH_DIVISOR;
                const i32 reduction   = NMP_REDUCTION + extra_plies * ONE_PLY;

                auto [test_board, _] = this_thread.make_null_move(board, ss);
                i32 score            = -search<NodeType::NONPV>(test_board, depth - reduction, ply + 1, -beta, -beta + 1, ss + 1, this_thread, sl);

                if (score >= beta) {
                    // Verification search to guard zugzwang
                    if (depth <= NMP_VERIFICATION_DEPTH || this_thread.min_nmp_ply > 0)
                        return is_win(score) ? beta : score;

                    this_thread.min_nmp_ply = ply + (depth - NMP_REDUCTION) * 3 / (4 * ONE_PLY);
                    score                   = search<NodeType::NONPV>(board, depth - NMP_REDUCTION, ply, beta - 1, beta, ss, this_thread, sl);
                    this_thread.min_nmp_ply = 0;

                    if (score >= beta)
                        return score;
                }
            }
        }

        int best_score = -INF_INT;
        Move best_move = Move::null();

        TTFlag tt_flag = FAIL_LOW;

        int moves_searched = 0;  // Moves searched
        int moves_seen     = 0;  // Moves movepicker has given

        MoveList seen_quiets;
        MoveList seen_noisies;

        bool skip_quiets = false;

        MovePicker<movegen::ALL_MOVES> picker(board, this_thread, tt_entry, ss);
        while (picker.has_next()) {
            if (this_thread.break_flag.load(std::memory_order_relaxed))
                return best_score;
            if (sl.out_of_nodes(this_thread.nodes)) {
                this_thread.break_flag.store(true, std::memory_order_relaxed);
                return best_score;
            }
            if (this_thread.nodes % 2048 == 0 && sl.out_of_time()) {
                this_thread.break_flag.store(true, std::memory_order_relaxed);
                return best_score;
            }

            const Move m = picker.get_next();

            if (m == ss->excluded)
                continue;

            if (ply == 0 && this_thread.root_moves.size() && !std::ranges::contains(this_thread.root_moves, m))
                continue;

            const auto is_quiet = [&board](const Move m) {
                // Captures and queen promos are noisy
                if (board.is_capture(m) || (m.type() == PROMOTION && m.promo() == chess::QUEEN))
                    return false;
                return true;
            };

            if (skip_quiets && is_quiet(m))
                continue;

            if (is_quiet(m))
                seen_quiets.add(m);
            else
                seen_noisies.add(m);

            moves_seen++;

            // TT prefetching
            this_thread.tt.prefetch(board.approximate_hash_after(m));

            ss->history_score = is_quiet(m) ? this_thread.get_quiet_history(board, ss, m) : 0;

            if (ply > 0 && !is_loss(best_score)) {
                // Late move pruning
                if (!skip_quiets && is_quiet(m) && moves_searched >= (6 + static_cast<i64>(depth) * depth / (ONE_PLY * ONE_PLY)) / (2 - improving)) {
                    skip_quiets = true;
                    continue;
                }

                // Futility pruning
                if (!board.in_check() && depth < FUTILITY_PRUNING_DEPTH && is_quiet(m) && ss->static_eval + FUTILITY_PRUNING_MARGIN + FUTILITY_PRUNING_SCALAR * depth / ONE_PLY < alpha) {
                    skip_quiets = true;
                    continue;
                }

                // History pruning
                if (depth <= MIN_HIST_PRUNING_DEPTH && ss->history_score < -HIST_PRUNING_MARGIN - HIST_PRUNING_SCALAR * depth / ONE_PLY) {
                    if (is_quiet(m))
                        skip_quiets = true;
                    continue;
                }

                // SEE pruning
                if (!see(board, m, -SEE_PRUNING_DEPTH_SCALAR * depth / ONE_PLY))
                    continue;
            }

            ss->conthist = this_thread.get_conthist_segment(board, m);

            this_thread.nodes++;
            moves_searched++;

            i32 extension = 0;
            // Singular extensions
            if (ply > 0 && depth >= SE_MIN_DEPTH && tt_hit && m == tt_entry->move() && tt_entry->fractional_depth() >= depth - SE_MIN_TT_DEPTH_DIFFERENCE && tt_entry->flag() != FAIL_LOW) {
                const i32 s_beta  = std::max(-INF_INT + 1, tt_entry->score() - depth / SE_BETA_DEPTH_SCALAR);
                const i32 s_depth = (depth - ONE_PLY) / (2 * ONE_PLY) * ONE_PLY;  // Verify at whole-ply depth.

                ss->excluded    = m;
                const i32 score = search<NodeType::NONPV>(board, s_depth, ply, s_beta - 1, s_beta, ss, this_thread, sl);
                ss->excluded    = Move::null();

                if (score < s_beta) {
                    if (!is_pv && score < s_beta - SE_DOUBLE_MARGIN)
                        extension = SE_DOUBLE_EXTENSION;
                    else
                        extension = SE_EXTENSION;
                }
                // Multicut
                else if (s_beta >= beta)
                    return s_beta;
                // Negative extentions
                else if (tt_entry->score() >= beta)
                    extension = -NEGEXT_REDUCTION;
            }

            i32 new_depth = depth + extension - ONE_PLY;

            auto [test_board, _] = this_thread.make_move(board, m, ss);

            i16 score;
            if (depth >= LMR_MIN_DEPTH && moves_searched >= 5 + 2 * (ply == 0) && !test_board.in_check()) {
                // Late move reduction
                i32 reduction = lmr_table[is_quiet(m)][depth / ONE_PLY][moves_searched];
                if (!is_pv)
                    reduction += LMR_NONPV;
                if (tt_hit && !is_quiet(tt_entry->move()))
                    reduction += LMR_TT_NOISY;

                ss->reduction = reduction / LMR_SCALE * ONE_PLY;

                score = -search<NodeType::NONPV>(test_board, new_depth - ss->reduction, ply + 1, -alpha - 1, -alpha, ss + 1, this_thread, sl);

                ss->reduction = 0;
                if (score > alpha)
                    score = -search<NodeType::NONPV>(test_board, new_depth, ply + 1, -alpha - 1, -alpha, ss + 1, this_thread, sl);
            }
            else if (!is_pv || moves_searched > 1)
                score = -search<NodeType::NONPV>(test_board, new_depth, ply + 1, -alpha - 1, -alpha, ss + 1, this_thread, sl);
            if (is_pv && (moves_searched == 1 || score > alpha))
                score = -search<is_pv>(test_board, new_depth, ply + 1, -beta, -alpha, ss + 1, this_thread, sl);

            if (score > best_score) {
                best_score = score;
                if (score > alpha) {
                    best_move = m;
                    tt_flag   = EXACT;
                    alpha     = score;
                    if constexpr (is_pv)
                        ss->pv.update(m, (ss + 1)->pv);
                }
            }
            if (score >= beta) {
                tt_flag                = BETA_CUTOFF;
                const i64 scaled_bonus = static_cast<i64>(HIST_BONUS_A) * depth + HIST_BONUS_B * ONE_PLY;
                const i32 bonus        = scaled_bonus * depth / (ONE_PLY * ONE_PLY);
                if (is_quiet(m)) {
                    this_thread.update_hist(board.stm, m, bonus);
                    this_thread.update_conthist(ss, board, m, bonus);
                    // History malus
                    for (const Move quiet_move : seen_quiets) {
                        if (quiet_move == m)
                            continue;
                        this_thread.update_hist(board.stm, quiet_move, -bonus);
                        this_thread.update_conthist(ss, board, quiet_move, -bonus);
                    }
                }
                else {
                    this_thread.update_capthist(board, m, bonus);
                    // History malus
                    for (const Move noisy_move : seen_noisies) {
                        if (noisy_move == m)
                            continue;
                        this_thread.update_hist(board.stm, noisy_move, -bonus);
                        this_thread.update_conthist(ss, board, noisy_move, -bonus);
                    }
                }
                break;
            }
        }

        if (!moves_seen) {
            if (board.in_check()) {
                return -MATE_SCORE + ply;
            }
            return 0;
        }

        if (prelude_config.tb_enabled)
            best_score = std::clamp(best_score, syzygy_min_score, syzygy_max_score);

        if (ss->excluded.is_null()) {
            // Adjust TT score for mates
            i32 tt_score = best_score;
            if (is_loss(best_score))
                tt_score = best_score - ply;
            else if (is_win(best_score))
                tt_score = best_score + ply;

            // Update correction histories
            if (!board.in_check() && (!board.is_capture(best_move) || best_move.is_null())
                && (tt_flag == EXACT || tt_flag == BETA_CUTOFF && best_score > ss->static_eval || tt_flag == FAIL_LOW && best_score < ss->static_eval))
                this_thread.update_corrhist(board, depth, best_score, ss->static_eval);

            Transposition new_entry = Transposition(board.hash, depth, tt_flag == FAIL_LOW ? tt_entry->move() : best_move, tt_flag, tt_score, is_pv);

            if (this_thread.tt.should_replace(*tt_entry, new_entry))
                this_thread.tt.set_entry(board.hash, new_entry);
        }

        return best_score;
    }

    // This can't take a board as a reference because is_legal can change the current board state for a few dozen clock cycles
    MoveEvaluation iterative_deepening(Board board, ThreadInfo& this_thread, SearchParams sp, Searcher* searcher) {
        this_thread.break_flag.store(false);
        this_thread.nodes          = 0;
        this_thread.seldepth       = 0;
        this_thread.min_root_score = -MATE_SCORE;
        this_thread.max_root_score = MATE_SCORE;
        this_thread.refresh(board);
        const bool is_main = this_thread.type == MAIN;

        traced_assert(!is_main || searcher != nullptr);

        i64 search_time;
        if (sp.mtime)
            search_time = sp.mtime;
        else
            search_time =
                (board.stm == WHITE ? sp.wtime : sp.btime) / (static_cast<double>(DEFAULT_MOVES_TO_GO) / 1024) + (board.stm == WHITE ? sp.winc : sp.binc) / (static_cast<double>(INC_DIVISOR) / 1024);

        if (search_time != 0)
            search_time = std::max<i64>(1, search_time - prelude_config.move_overhead);

        SearchLimit depth_one_sl(sp.time, 0, sp.nodes);
        SearchLimit main_sl(sp.time, search_time, sp.nodes);

        auto stack      = std::make_unique<std::array<SearchStack, MAX_PLY + 3>>();
        SearchStack* ss = reinterpret_cast<SearchStack*>(stack->data() + 2);

        std::memset(static_cast<void*>(stack.get()), 0, sizeof(SearchStack) * (MAX_PLY + 3));

        const i32 depth = static_cast<i32>(std::min(sp.depth, MAX_PLY)) * ONE_PLY;

        i32 last_score{};
        PVList last_pv{};

        // Of all the legal moves, which one will favor STM the most according to the NNUE?
        const Move net_predicted_move = [&]() {
            const MoveList moves = movegen::generate_moves(board, movegen::ALL_MOVES);
            std::vector<std::pair<Move, i32>> move_eval_pairs;
            move_eval_pairs.reserve(moves.size());
            
            for (const Move m : moves) {
                const i32 eval = -nnue->Evaluate(MantaRayAdapter(board.move(m))); // Flip the sign since board.move flips STM
                move_eval_pairs.push_back(std::make_pair(m, eval));
            }
            
            return std::ranges::max(move_eval_pairs, {}, [](const auto& a){ return a.second; }).first;
        }();

        usize depths_of_agreement{}; // Number of depths where the best move has agreed with the net's prediction

        auto count_nodes = [&]() {
            u64 nodes = this_thread.nodes;
            if (searcher == nullptr)
                return nodes;
            for (ThreadInfo& w : searcher->worker_data)
                nodes += w.nodes;
            return nodes;
        };

        if (is_main && !prelude_config.uci_enabled) {
            cursor::home();
            cursor::clear_all();

            cout << board << "\n" << endl;
        }

        const auto get_soft_time = [&]() {
            return depths_of_agreement > 3 ? search_time * 0.45 : search_time * 0.6;
        };

        this_thread.root_moves = MoveList{};
        if (prelude_config.tb_enabled && !board.can_castle(WHITE) && !board.can_castle(BLACK) && board.pieces().popcount() <= tb::pieces) {
            MoveList root_moves;
            const TableProbe result = tb::probe_root(root_moves, board, this_thread.presearch_hash_history.contains(board.hash));  // Doesn't include current hash

            if (result != TableProbe::FAILED) {
                this_thread.root_moves = root_moves;
                switch (result) {
                    case TableProbe::WIN:
                        this_thread.min_root_score = TB_MATE_SCORE;
                        break;
                    case TableProbe::DRAW:
                        this_thread.min_root_score = this_thread.max_root_score = 0;
                        break;
                    case TableProbe::LOSS:
                        this_thread.max_root_score = -TB_MATE_SCORE;
                    default:
                        break;
                }
            }
        }

        for (i32 curr_depth = ONE_PLY; curr_depth <= depth; curr_depth += ONE_PLY) {
            SearchLimit& sl = curr_depth == ONE_PLY ? depth_one_sl : main_sl;

            i32 score = 0;

            auto search_cancelled = [&]() {
                if (this_thread.type == MAIN)
                    return sl.out_of_nodes(count_nodes()) || sl.out_of_time() || this_thread.break_flag.load(std::memory_order_relaxed);
                else
                    return this_thread.break_flag.load(std::memory_order_relaxed) || (sp.soft_nodes > 0 && count_nodes() > sp.soft_nodes);
            };

            if (curr_depth < MIN_ASP_WINDOW_DEPTH)
                score = search<PV>(board, curr_depth, 0, -INF_I16, INF_I16, ss, this_thread, sl);
            else {
                int delta = INITIAL_ASP_WINDOW;

                while (!search_cancelled()) {
                    const i32 alpha = std::max(last_score - delta, -INF_I16);
                    const i32 beta  = std::min(last_score + delta, INF_I16);
                    score           = search<PV>(board, curr_depth, 0, alpha, beta, ss, this_thread, sl);
                    if (score <= alpha || score >= beta)
                        delta *= static_cast<double>(ASP_WIDENING_FACTOR) / 1024;
                    else
                        break;
                }
            }

            if (curr_depth == ONE_PLY) {
                last_score = score;
                last_pv    = ss->pv;
            }

            if (search_cancelled())
                break;

            if (is_main) {
                searcher->update_status(board, curr_depth / ONE_PLY, score, ss->pv);
                if (prelude_config.uci_enabled)
                    cout << searcher->report_uci(board) << endl;
                else
                    cout << searcher->report_pretty(board) << endl;
            }

            last_score = score;
            last_pv    = ss->pv;

            if (ss->pv.moves[0] == net_predicted_move) {
                depths_of_agreement += 1;
            }
            else {
                depths_of_agreement = 0;
            }

            if (sp.soft_nodes > 0 && count_nodes() > sp.soft_nodes)
                break;

            if (is_main) {
                // Go mate
                if (sp.mate > 0 && static_cast<usize>((MATE_SCORE - std::abs(score)) / 2 + 1) <= sp.mate)
                    break;

                // Soft TM
                const u64 soft_time = get_soft_time();
                if (soft_time > 0 && static_cast<i64>(sp.time.elapsed()) >= soft_time)
                    break;
            }
        }

        if (is_main) {
            cout << "info nodes " << count_nodes() << endl;
            cout << "bestmove " << last_pv.moves[0].str() << endl;
        }

        this_thread.break_flag.store(true, std::memory_order_relaxed);

        traced_assert(last_pv.length > 0);
        traced_assert(!last_pv.moves[0].is_null());
#ifndef NDEBUG
        MoveList moves = movegen::generate_moves(board, movegen::ALL_MOVES);
        if (std::find(moves.begin(), moves.end(), last_pv.moves[0]) == moves.end()) {
            cerr << "Illegal first move in PV line" << endl;
            cout << board << endl;
            cerr << last_pv.moves[0].str() << endl;
            std::exit(-1);
        }
#endif
        return MoveEvaluation(last_pv.moves[0], last_score);
    }

    void bench() {
        u64 total_nodes      = 0;
        double total_time_ms = 0.0;

        cout << "Starting benchmark with depth " << BENCH_DEPTH << endl;

        std::array<std::string, 50> fens = {
            "r3k2r/2pb1ppp/2pp1q2/p7/1nP1B3/1P2P3/P2N1PPP/R2QK2R w KQkq a6 0 14",
            "4rrk1/2p1b1p1/p1p3q1/4p3/2P2n1p/1P1NR2P/PB3PP1/3R1QK1 b - - 2 24",
            "r3qbrk/6p1/2b2pPp/p3pP1Q/PpPpP2P/3P1B2/2PB3K/R5R1 w - - 16 42",
            "6k1/1R3p2/6p1/2Bp3p/3P2q1/P7/1P2rQ1K/5R2 b - - 4 44",
            "8/8/1p2k1p1/3p3p/1p1P1P1P/1P2PK2/8/8 w - - 3 54",
            "7r/2p3k1/1p1p1qp1/1P1Bp3/p1P2r1P/P7/4R3/Q4RK1 w - - 0 36",
            "r1bq1rk1/pp2b1pp/n1pp1n2/3P1p2/2P1p3/2N1P2N/PP2BPPP/R1BQ1RK1 b - - 2 10",
            "3r3k/2r4p/1p1b3q/p4P2/P2Pp3/1B2P3/3BQ1RP/6K1 w - - 3 87",
            "2r4r/1p4k1/1Pnp4/3Qb1pq/8/4BpPp/5P2/2RR1BK1 w - - 0 42",
            "4q1bk/6b1/7p/p1p4p/PNPpP2P/KN4P1/3Q4/4R3 b - - 0 37",
            "2q3r1/1r2pk2/pp3pp1/2pP3p/P1Pb1BbP/1P4Q1/R3NPP1/4R1K1 w - - 2 34",
            "1r2r2k/1b4q1/pp5p/2pPp1p1/P3Pn2/1P1B1Q1P/2R3P1/4BR1K b - - 1 37",
            "r3kbbr/pp1n1p1P/3ppnp1/q5N1/1P1pP3/P1N1B3/2P1QP2/R3KB1R b KQkq b3 0 17",
            "8/6pk/2b1Rp2/3r4/1R1B2PP/P5K1/8/2r5 b - - 16 42",
            "1r4k1/4ppb1/2n1b1qp/pB4p1/1n1BP1P1/7P/2PNQPK1/3RN3 w - - 8 29",
            "8/p2B4/PkP5/4p1pK/4Pb1p/5P2/8/8 w - - 29 68",
            "3r4/ppq1ppkp/4bnp1/2pN4/2P1P3/1P4P1/PQ3PBP/R4K2 b - - 2 20",
            "5rr1/4n2k/4q2P/P1P2n2/3B1p2/4pP2/2N1P3/1RR1K2Q w - - 1 49",
            "1r5k/2pq2p1/3p3p/p1pP4/4QP2/PP1R3P/6PK/8 w - - 1 51",
            "q5k1/5ppp/1r3bn1/1B6/P1N2P2/BQ2P1P1/5K1P/8 b - - 2 34",
            "r1b2k1r/5n2/p4q2/1ppn1Pp1/3pp1p1/NP2P3/P1PPBK2/1RQN2R1 w - - 0 22",
            "r1bqk2r/pppp1ppp/5n2/4b3/4P3/P1N5/1PP2PPP/R1BQKB1R w KQkq - 0 5",
            "r1bqr1k1/pp1p1ppp/2p5/8/3N1Q2/P2BB3/1PP2PPP/R3K2n b Q - 1 12",
            "r1bq2k1/p4r1p/1pp2pp1/3p4/1P1B3Q/P2B1N2/2P3PP/4R1K1 b - - 2 19",
            "r4qk1/6r1/1p4p1/2ppBbN1/1p5Q/P7/2P3PP/5RK1 w - - 2 25",
            "r7/6k1/1p6/2pp1p2/7Q/8/p1P2K1P/8 w - - 0 32",
            "r3k2r/ppp1pp1p/2nqb1pn/3p4/4P3/2PP4/PP1NBPPP/R2QK1NR w KQkq - 1 5",
            "3r1rk1/1pp1pn1p/p1n1q1p1/3p4/Q3P3/2P5/PP1NBPPP/4RRK1 w - - 0 12",
            "5rk1/1pp1pn1p/p3Brp1/8/1n6/5N2/PP3PPP/2R2RK1 w - - 2 20",
            "8/1p2pk1p/p1p1r1p1/3n4/8/5R2/PP3PPP/4R1K1 b - - 3 27",
            "8/4pk2/1p1r2p1/p1p4p/Pn5P/3R4/1P3PP1/4RK2 w - - 1 33",
            "8/5k2/1pnrp1p1/p1p4p/P6P/4R1PK/1P3P2/4R3 b - - 1 38",
            "8/8/1p1kp1p1/p1pr1n1p/P6P/1R4P1/1P3PK1/1R6 b - - 15 45",
            "8/8/1p1k2p1/p1prp2p/P2n3P/6P1/1P1R1PK1/4R3 b - - 5 49",
            "8/8/1p4p1/p1p2k1p/P2n1P1P/4K1P1/1P6/3R4 w - - 6 54",
            "8/8/1p4p1/p1p2k1p/P2n1P1P/4K1P1/1P6/6R1 b - - 6 59",
            "8/5k2/1p4p1/p1pK3p/P2n1P1P/6P1/1P6/4R3 b - - 14 63",
            "8/1R6/1p1K1kp1/p6p/P1p2P1P/6P1/1Pn5/8 w - - 0 67",
            "1rb1rn1k/p3q1bp/2p3p1/2p1p3/2P1P2N/PP1RQNP1/1B3P2/4R1K1 b - - 4 23",
            "4rrk1/pp1n1pp1/q5p1/P1pP4/2n3P1/7P/1P3PB1/R1BQ1RK1 w - - 3 22",
            "r2qr1k1/pb1nbppp/1pn1p3/2ppP3/3P4/2PB1NN1/PP3PPP/R1BQR1K1 w - - 4 12",
            "2r2k2/8/4P1R1/1p6/8/P4K1N/7b/2B5 b - - 0 55",
            "6k1/5pp1/8/2bKP2P/2P5/p4PNb/B7/8 b - - 1 44",
            "2rqr1k1/1p3p1p/p2p2p1/P1nPb3/2B1P3/5P2/1PQ2NPP/R1R4K w - - 3 25",
            "r1b2rk1/p1q1ppbp/6p1/2Q5/8/4BP2/PPP3PP/2KR1B1R b - - 2 14",
            "6r1/5k2/p1b1r2p/1pB1p1p1/1Pp3PP/2P1R1K1/2P2P2/3R4 w - - 1 36",
            "rnbqkb1r/pppppppp/5n2/8/2PP4/8/PP2PPPP/RNBQKBNR b KQkq c3 0 2",
            "2rr2k1/1p4bp/p1q1p1p1/4Pp1n/2PB4/1PN3P1/P3Q2P/2RR2K1 w - f6 0 20",
            "3br1k1/p1pn3p/1p3n2/5pNq/2P1p3/1PN3PP/P2Q1PB1/4R1K1 w - - 0 23",
            "2r2b2/5p2/5k2/p1r1pP2/P2pB3/1P3P2/K1P3R1/7R w - - 23 93"
        };

        for (auto fen : fens) {
            if (fen.empty())
                continue;  // Skip empty lines

            Board board = Board(fen);

            // Set up for iterative deepening
            std::atomic<bool> bench_break_flag(false);
            TranspositionTable tt;
            std::unique_ptr<search::ThreadInfo> this_thread = std::make_unique<search::ThreadInfo>(search::ThreadType::SECONDARY, tt, bench_break_flag);
            Stopwatch<std::chrono::milliseconds> time;

            tt.clear();

            // Start the iterative deepening search
            search::iterative_deepening(board, *this_thread, search::SearchParams(time, BENCH_DEPTH, 0, 0, 0, 0, 0, 0, 0, 0));

            u64 duration_ms = time.elapsed();

            total_nodes += this_thread->nodes;
            total_time_ms += duration_ms;

            cout << "FEN: " << fen << endl;
            cout << "Nodes: " << format_num(this_thread->nodes.load()) << ", Time: " << format_time(duration_ms) << endl;
            cout << "----------------------------------------" << endl;
        }

        cout << "Benchmark Completed." << endl;
        cout << "Total Nodes: " << format_num(total_nodes) << endl;
        cout << "Total Time: " << format_time(total_time_ms) << endl;
        int nps = INF_INT;
        if (total_time_ms > 0) {
            nps = static_cast<u64>((total_nodes / total_time_ms) * 1000);
            cout << "Average NPS: " << format_num(nps) << endl;
        }
        cout << total_nodes << " nodes " << nps << " nps" << endl;
    }
}