#include "ttable.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <thread>
#include <vector>

#include "tunable.h"

using namespace chess;

static_assert(MAX_PLY * ONE_PLY <= std::numeric_limits<u16>::max());

Transposition::Transposition() {
    zobrist = 0;
    depth   = 0;
    move    = Move();
    flag    = 0;
    score   = 0;
    age     = 0;
}

Transposition::Transposition(u64 zobrist_key, u16 depth, Move best_move, u8 flag, i16 score) {
    this->zobrist = zobrist_key;
    this->depth   = depth;
    this->move    = best_move;
    this->flag    = flag;
    this->score   = score;
    age           = 0;
}

TranspositionTable::TranspositionTable(usize size_in_mb) {
    table = nullptr;
    age   = 0;
    reserve(size_in_mb);
}

TranspositionTable::~TranspositionTable() {
    if (table != nullptr)
        std::free(table);
}


void TranspositionTable::clear(usize thread_count) {
    traced_assert(thread_count > 0);

    std::vector<std::thread> threads;

    auto clear_tt = [&](usize thread_id) {
        // The segment length is the number of entries each thread must clear
        // To find where your thread should start (in entries), you can do thread_id * segment_length
        // Converting segment length into the number of entries to clear can be done via length * bytes per entry

        usize start = (size * thread_id) / thread_count;
        usize end   = std::min((size * (thread_id + 1)) / thread_count, size);

        std::memset(table + start, 0, (end - start) * sizeof(Transposition));
    };

    for (usize thread = 1; thread < thread_count; thread++)
        threads.emplace_back(clear_tt, thread);

    clear_tt(0);

    for (std::thread& t : threads)
        if (t.joinable())
            t.join();
}

void TranspositionTable::reserve(usize new_size_mib) {
    traced_assert(new_size_mib > 0);
    // Find number of bytes allowed
    size = new_size_mib * 1024ULL * 1024ULL / sizeof(Transposition);
#ifndef NDEBUG
    std::cout << "info string Allocating " << size << " entries" << std::endl;
#endif
    if (table != nullptr)
        std::free(table);
    table = static_cast<Transposition*>(std::malloc(size * sizeof(Transposition)));
}

u64 TranspositionTable::index(u64 key) {
    return static_cast<u64>((static_cast<u128>(key) * static_cast<u128>(size)) >> 64);
}

void TranspositionTable::prefetch(u64 key) {
    __builtin_prefetch(this->get_entry(key));
}

void TranspositionTable::set_entry(u64 key, Transposition& entry) {
    entry.age         = age;
    table[index(key)] = entry;
}

Transposition* TranspositionTable::get_entry(u64 key) {
    return &table[index(key)];
}

void TranspositionTable::update_age() {
    age++;
}

bool TranspositionTable::should_replace(const Transposition& entry, const Transposition& new_entry) const {
    return new_entry.flag == EXACT || new_entry.zobrist != entry.zobrist || new_entry.age != entry.age || new_entry.depth < entry.depth + TT_MIN_REPLACEMENT_DEPTH_DIFF;
}

usize TranspositionTable::hashfull() const {
    usize samples = std::min((u64) 1000, size);
    usize hits    = 0;
    for (usize sample = 0; sample < samples; sample++)
        hits += table[sample].zobrist != 0;
    usize hash = (int) (hits / (double) samples * 1000);
    traced_assert(hash <= 1000);
    return hash;
}