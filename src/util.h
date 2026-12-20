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
#include <cstring>
#include <string_view>

#include "pvlist.h"
#include "types.h"

#include "../external/fmt/fmt/format.h"
#include "../external/fmt/fmt/color.h"
#include "../external/singularity/src/assert.h"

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

// Formats a number with commas
inline std::string format_num(const i64 v) {
    auto s = std::to_string(v);

    int n = s.length() - 3;
    if (v < 0)
        n--;
    while (n > 0) {
        s.insert(n, ",");
        n -= 3;
    }

    return s;
}

inline std::string suffix_num(double num) {
    std::string suffix = "";
    if (num >= 1'000'000'000 * 10.0) {
        num /= 1'000'000'000;
        suffix = "G";
    }
    else if (num >= 1'000'000 * 10.0) {
        num /= 1'000'000;
        suffix = "M";
    }
    else if (num >= 1'000 * 10.0) {
        num /= 1'000;
        suffix = "K";
    }

    return fmt::format("{:.2f}{}", num, suffix);
}

// Score color
inline std::string get_colored_score(const int cp) {
    const double wdl       = 2 / (1 + std::pow(std::numbers::e, -(cp / 400.0f))) - 1;
    const double color_wdl = std::clamp(wdl * 1.5f, -1.0, 1.0);
    u8 r, g, b;

    const auto lerp = [](const double a, const double b, const double t) { return a + t * (b - a); };

    if (color_wdl < 0) {
        const double t = color_wdl + 1.0;
        r              = static_cast<u8>(lerp(255, 255, t));  // red stays max
        g              = static_cast<u8>(lerp(0, 255, t));    // green rises
        b              = static_cast<u8>(lerp(0, 255, t));    // blue rises
    }
    else {
        const double t = color_wdl;                           // maps 0 -> 1
        r              = static_cast<u8>(lerp(255, 0, t));    // red drops
        g              = static_cast<u8>(lerp(255, 255, t));  // green stays max
        b              = static_cast<u8>(lerp(255, 0, t));    // blue drops
    }

    return fmt::format(fmt::fg(fmt::rgb(r, g, b)), "{:+.2f}", cp / 100.0f);
}

inline std::string get_pretty_pv(const PVList& pv, const usize num_to_show = 12, const u8 color_decay = 10, const u8 min_color = 96) {
    std::ostringstream oss;
    fmt::rgb color(255, 255, 255);

    const usize end_idx = std::min<usize>(num_to_show, pv.length);

    for (usize idx = 0; idx < end_idx; idx++) {
        oss << fmt::format(fg(color), "{}", pv.moves[idx].str());
        if (idx != end_idx - 1)
            oss << " ";

        color.r -= color_decay;
        color.g -= color_decay;
        color.b -= color_decay;

        color.r = std::max(color.r, min_color);
        color.g = std::max(color.g, min_color);
        color.b = std::max(color.b, min_color);
    }

    const usize remaining = pv.length - end_idx;
    if (remaining > 0)
        oss << fmt::format(fg(color), " ({} remaining)", remaining);

    return oss.str();
}
