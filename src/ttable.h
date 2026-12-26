#pragma once

#include "types.h"

#include "../external/singularity/src/move.h"

#include <vector>
#include <thread>
#include <cstring>

struct Transposition {
    u64 zobrist;
    u16 depth;
    chess::Move move;
    i16 score;
    u8 flag;
    u8 age;

    Transposition();
    Transposition(u64 zobrist_key, u16 depth, chess::Move best_move, u8 flag, i16 score);
};

static_assert(sizeof(Transposition) == 16);

class TranspositionTable {
    Transposition* table;
    u8 age;

   public:
    u64 size;

    TranspositionTable(usize size_in_mb = 16);
    ~TranspositionTable();


    void clear(usize thread_count = 1);

    void reserve(usize new_size_mib);

    u64 index(u64 key);

    void prefetch(u64 key);

    void set_entry(u64 key, Transposition& entry);
    Transposition* get_entry(u64 key);

    void update_age();

    bool should_replace(const Transposition& entry, const Transposition& new_entry) const;

    usize hashfull() const;
};