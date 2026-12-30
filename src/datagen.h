#pragma once

#include "types.h"

namespace search {
    struct ThreadInfo;
}

namespace datagen {
    constexpr usize RAND_MOVES = 8;

    void gen_fens(u64 num_fens, u64 seed, const std::string& book_path, search::ThreadInfo& this_thread);
}
