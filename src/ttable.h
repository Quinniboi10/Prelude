#pragma once

#include "types.h"

#include "../external/singularity/src/move.h"

#include <vector>
#include <thread>
#include <cstring>

class Transposition {
    u64 hash_;
    u16 depth_;
    chess::Move move_;
    i16 score_;
    u8 flag_pv_;  // First bit is the PV bool, last 7 represent the flag type
    u8 age_;

    static_assert(sizeof(flag_pv_) == 1);

   public:
    Transposition();
    Transposition(u64 hash, u16 depth, chess::Move best_move, u8 flag, i16 score, bool is_pv);

    u64 hash() const {
        return this->hash_;
    }
    u16 fractional_depth() const {
        return this->depth_;
    }
    chess::Move move() const {
        return this->move_;
    }
    i16 score() const {
        return this->score_;
    }
    TTFlag flag() const {
        return static_cast<TTFlag>(this->flag_pv_ & ~(1 << 7));
    }
    bool is_pv() const {
        return this->flag_pv_ >> 7;
    }
    u8 age() const {
        return this->age_;
    }

    void set_age(u8 age) {
        this->age_ = age;
    }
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

    const Transposition& get_entry(u64 key);
    void set_entry(const Transposition& entry);

    void update_age();

    bool should_replace(const Transposition& entry, const Transposition& new_entry) const;

    usize hashfull() const;
};