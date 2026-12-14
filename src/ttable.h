#pragma once

#include "types.h"

#include "../external/singularity/src/move.h"

#include <vector>
#include <thread>
#include <cstring>

struct Transposition {
    u64  zobrist;
    chess::Move move;
    i16  score;
    u8   flag;
    u8   depth;
    u8   age;

    Transposition();
    Transposition(u64 zobristKey, chess::Move bestMove, u8 flag, i16 score, u8 depth);
};

class TranspositionTable {
    Transposition* table;
    u8             age;

   public:
    u64 size;

    TranspositionTable(usize sizeInMB = 16);
    ~TranspositionTable();


    void clear(usize threadCount = 1);

    void reserve(usize newSizeMiB);

    u64 index(u64 key);

    void prefetch(u64 key);

    void setEntry(u64 key, Transposition& entry);
    Transposition* getEntry(u64 key);

    void updateAge();

    bool shouldReplace(const Transposition& entry, const Transposition& newEntry) const;

    usize hashfull();
};