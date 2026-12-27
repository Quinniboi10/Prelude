#include "analyst.h"
#include "../external/singularity/src/board.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>

namespace analyst {
    namespace {
        constexpr usize INPUTS = 768, FIRST = 2048, SECOND = 512, HEADS = 8;
        constexpr usize COUNT = (INPUTS + 1) * FIRST + (FIRST + 1) * SECOND + (SECOND + 1) * HEADS;
        static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559 && std::endian::native == std::endian::little);

        // Loaded once at startup. The 44-byte file header would misalign the feature rows.
        alignas(64) std::array<float, COUNT> weights;
        float scale, offset;

        u32 crc32(u32 crc, std::span<const std::byte> bytes) {
            static constexpr auto table = [] {
                std::array<u32, 256> values{};
                for (u32 i = 0; i < values.size(); ++i) {
                    auto r = i;
                    for (int j = 0; j < 8; ++j)
                        r = (r >> 1) ^ ((r & 1) ? 0xedb88320u : 0u);
                    values[i] = r;
                }
                return values;
            }();
            crc = ~crc;
            for (auto byte : bytes)
                crc = (crc >> 8) ^ table[(crc ^ std::to_integer<u8>(byte)) & 255];
            return ~crc;
        }

        float sigmoid(float x) {
            const float v = std::exp(-std::abs(x));
            return x < 0 ? v / (1.0f + v) : 1.0f / (1.0f + v);
        }

        template<usize N>
        float dot(const std::array<float, N>& values, const float* row) {
            std::array<float, 16> partial{};
            static_assert(N % partial.size() == 0);
            for (usize i = 0; i < N; i += partial.size())
                for (usize j = 0; j < partial.size(); ++j)
                    partial[j] += values[i + j] * row[i + j];
            return std::accumulate(partial.begin(), partial.end(), 0.0f);
        }
    }

    bool load(std::span<const std::byte> bytes) {
        // Magic, version, dimensions, parameter count, calibration and CRC over header prefix + weights.
        std::array<u32, 11> header;
        if (bytes.size() != sizeof(header) + sizeof(weights))
            return false;
        std::memcpy(header.data(), bytes.data(), sizeof(header));
        if (std::memcmp(header.data(), "ANLYST1\0", 8) || header[2] != 1 || header[3] != INPUTS || header[4] != FIRST || header[5] != SECOND || header[6] != HEADS || header[7] != COUNT)
            return false;
        const auto payload = bytes.subspan(sizeof(header));
        if (crc32(crc32(0, bytes.first(40)), payload) != header[10])
            return false;
        scale  = std::bit_cast<float>(header[8]);
        offset = std::bit_cast<float>(header[9]);
        std::memcpy(weights.data(), payload.data(), payload.size());
        return scale > 0 && std::isfinite(scale) && std::isfinite(offset) && std::all_of(weights.begin(), weights.end(), [](float x) { return std::isfinite(x); });
    }

    float complexity(const chess::Board& board) {
        const float* ft  = weights.data();
        const float* b0  = ft + INPUTS * FIRST;
        const float* w1  = b0 + FIRST;
        const float* b1  = w1 + SECOND * FIRST;
        const float* w2  = b1 + SECOND;
        const float* b2  = w2 + HEADS * SECOND;
        const auto stm   = board.stm;
        const int pieces = board.pieces().popcount();
        const auto king  = board.pieces(stm, chess::KING);
        if (king.popcount() != 1 || board.pieces(~stm, chess::KING).popcount() != 1 || pieces > 32)
            return MEAN_COMPLEXITY;

        // Encode the side to move as White and mirror its king to files a-d.
        const int flip = (stm == chess::BLACK ? 56 : 0) ^ (king.get_lsb().file() >= chess::FILE_E ? 7 : 0);
        alignas(64) std::array<float, FIRST> x{};
        for (auto color : chess::COLORS) {
            for (auto type : chess::PIECE_TYPES) {
                auto occupied   = board.pieces(color, type);
                const int plane = int(type) + (color == stm ? 0 : 6);
                while (occupied.has_data()) {
                    const int index  = plane * 64 + (occupied.pop_lsb().sq ^ flip);
                    const float* row = ft + index * FIRST;
                    for (usize i = 0; i < FIRST; ++i)
                        x[i] += row[i];
                }
            }
        }

        for (usize i = 0; i < FIRST; ++i) {
            const float v = x[i] + b0[i];
            x[i]          = v * sigmoid(v);
        }
        alignas(64) std::array<float, SECOND> y;
        for (usize i = 0; i < SECOND; ++i) {
            const float v = b1[i] + dot(x, w1 + i * FIRST);
            y[i]          = v * sigmoid(v);
        }

        const usize bucket = (pieces - 2) / 4;
        const float logit  = b2[bucket] + dot(y, w2 + bucket * SECOND);
        return sigmoid(scale * logit + offset);
    }
}
