#pragma once

#include "types.h"

namespace search {
    struct ThreadData;
}

constexpr i32 MAX_OPENING_IMBALANCE = 400;

namespace datagen {
    constexpr usize RAND_MOVES = 6;

    void gen_fens(u64 num_fens, u64 seed, const std::string& book_path, search::ThreadData& this_thread);
}
