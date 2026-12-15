#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <iterator>
#include <string>
#include <type_traits>
#include <bit>
#include <vector>
#include <sstream>
#include "../external/singularity/src/assert.h"
#include <cstring>
#include <string_view>

#include "types.h"
#include "../external/fmt/fmt/format.h"

inline std::string merge_from_index(const std::vector<std::string>& arr, usize n) {
    std::ostringstream oss;
    for (usize i = n; i < arr.size(); ++i) {
        if (i > n)
            oss << ' ';
        oss << arr[i];
    }
    return oss.str();
}

static inline const u16 LE                = 1;
static inline const bool IS_LITTLE_ENDIAN = *reinterpret_cast<const char*>(&LE) == 1;

// Function from stockfish
template<typename IntType>
inline IntType read_little_endian(std::istream& stream) {
    IntType result;

    if (IS_LITTLE_ENDIAN)
        stream.read(reinterpret_cast<char*>(&result), sizeof(IntType));
    else {
        std::uint8_t u[sizeof(IntType)];
        std::make_unsigned_t<IntType> v = 0;

        stream.read(reinterpret_cast<char*>(u), sizeof(IntType));
        for (usize i = 0; i < sizeof(IntType); ++i)
            v = (v << 8) | u[sizeof(IntType) - i - 1];

        std::memcpy(&result, &v, sizeof(IntType));
    }

    return result;
}

template<typename T, typename U>
inline void deep_fill(T& dest, const U& val) {
    dest = val;
}

template<typename T, std::size_t N, typename U>
inline void deep_fill(std::array<T, N>& arr, const U& value) {
    for (auto& element : arr) {
        deep_fill(element, value);
    }
}


// Fancy formats a time
inline std::string format_time(u64 time_in_ms) {
    long long seconds = time_in_ms / 1000;
    long long hours   = seconds / 3600;
    seconds %= 3600;
    long long minutes = seconds / 60;
    seconds %= 60;

    std::string result;

    if (hours > 0)
        result += std::to_string(hours) + "h ";
    if (minutes > 0 || hours > 0)
        result += std::to_string(minutes) + "m ";
    if (seconds > 0 || minutes > 0 || hours > 0)
        result += std::to_string(seconds) + "s";
    if (result == "")
        return std::to_string(time_in_ms) + "ms";
    return result;
}

inline std::string pad_str(std::string str, i64 target, u64 min_padding = 2) {
    i64 padding = std::max<i64>(target - static_cast<i64>(str.length()), min_padding);
    for (i64 i = 0; i < padding; i++)
        str += " ";
    return str;
}

inline int find_index_of(const auto arr, std::string entry) {
    auto it = std::find(arr.begin(), arr.end(), entry);
    if (it != arr.end()) {
        return std::distance(arr.begin(), it);  // Calculate the index
    }
    return -1;  // Not found
}