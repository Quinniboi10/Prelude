#pragma once

#include "../external/singularity/src/assert.h"
#include "../external/singularity/src/numbers.h"
#include <string_view>
#include <array>

// TT flags
enum TTFlag : u8 {
    UNDEFINED,
    FAIL_LOW,
    BETA_CUTOFF,
    EXACT
};

struct Colors {
    // ANSI codes for colors https://raw.githubusercontent.com/fidian/ansi/master/images/color-codes.png
    static constexpr std::string_view RESET = "\033[0m";

    // Basic colors
    static constexpr std::string_view BLACK   = "\033[30m";
    static constexpr std::string_view RED     = "\033[31m";
    static constexpr std::string_view GREEN   = "\033[32m";
    static constexpr std::string_view YELLOW  = "\033[33m";
    static constexpr std::string_view BLUE    = "\033[34m";
    static constexpr std::string_view MAGENTA = "\033[35m";
    static constexpr std::string_view CYAN    = "\033[36m";
    static constexpr std::string_view WHITE   = "\033[37m";

    // Bright colors
    static constexpr std::string_view BRIGHT_BLACK   = "\033[90m";
    static constexpr std::string_view BRIGHT_RED     = "\033[91m";
    static constexpr std::string_view BRIGHT_GREEN   = "\033[92m";
    static constexpr std::string_view BRIGHT_YELLOW  = "\033[93m";
    static constexpr std::string_view BRIGHT_BLUE    = "\033[94m";
    static constexpr std::string_view BRIGHT_MAGENTA = "\033[95m";
    static constexpr std::string_view BRIGHT_GYAN    = "\033[96m";
    static constexpr std::string_view BRIGHT_WHITE   = "\033[97m";

    static constexpr std::string_view GREY = BRIGHT_BLACK;
};

template<usize size>
class U4Array {
    static_assert(size % 2 == 0);

    std::array<u8, size / 2> data;

   public:
    U4Array() {
        data.fill(0);
    }

    u8 operator[](usize index) const {
        traced_assert(index < size);
        if (index % 2 == 0)
            return data[index / 2] & 0b1111;
        return data[index / 2] >> 4;
    }

    void set(usize index, u8 value) {
        traced_assert(value == (value & 0b1111));
        if (index % 2 == 0) {
            data[index / 2] &= 0b11110000;
            data[index / 2] |= value;
        }
        else {
            data[index / 2] &= 0b1111;
            data[index / 2] |= value << 4;
        }
    }
};

template<typename Type, usize size>
class Stack {
    std::array<Type, size> underlying;
    usize ptr;

   public:
    Stack() {
        ptr = 0;
    }

    void push(const Type& t) {
        traced_assert(ptr < size);
        underlying[ptr++] = t;
    }
    Type pop() {
        traced_assert(ptr > 0);
        return underlying[--ptr];
    }
    const Type& top() const {
        traced_assert(ptr > 0);
        return underlying[ptr - 1];
    }
    Type& top_as_reference() {
        traced_assert(ptr > 0);
        return underlying[ptr - 1];
    }
    void clear() {
        ptr = 0;
    }
};
