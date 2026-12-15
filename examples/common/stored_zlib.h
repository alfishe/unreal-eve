// unreal-eve examples - a zlib stream without a compressor (stored deflate blocks) and
// CRC-32: enough to feed CMD_INFLATE and CMD_LOADIMAGE and to check CMD_MEMCRC.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace example
{

// A zlib stream of stored (uncompressed) deflate blocks: enough for CMD_INFLATE, no
// compressor needed.
inline std::vector<uint8_t> ZlibStored(const std::vector<uint8_t>& data)
{
    constexpr uint8_t kCmf = 0x78, kFlg = 0x01;       // deflate, 32 KB window; header check
    constexpr size_t kMaxBlock = 0xFFFF;              // stored block length limit
    constexpr uint8_t kFinal = 1, kStored = 0;        // BFINAL, BTYPE 00
    constexpr uint32_t kAdlerMod = 65521;
    std::vector<uint8_t> out = {kCmf, kFlg};
    size_t pos = 0;
    do
    {
        const size_t n = std::min(kMaxBlock, data.size() - pos);
        const bool last = pos + n == data.size();
        out.push_back(last ? kFinal : kStored);
        out.push_back(static_cast<uint8_t>(n));
        out.push_back(static_cast<uint8_t>(n >> 8));
        out.push_back(static_cast<uint8_t>(~n));
        out.push_back(static_cast<uint8_t>(~n >> 8));
        out.insert(out.end(), data.begin() + static_cast<std::ptrdiff_t>(pos),
                   data.begin() + static_cast<std::ptrdiff_t>(pos + n));
        pos += n;
    } while (pos < data.size());
    uint32_t a = 1, b = 0; // Adler-32, big-endian at the end
    for (uint8_t byte : data)
    {
        a = (a + byte) % kAdlerMod;
        b = (b + a) % kAdlerMod;
    }
    const uint32_t adler = (b << 16) | a;
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<uint8_t>(adler >> shift));
    return out;
}

inline uint32_t Crc32(const std::vector<uint8_t>& data)
{
    constexpr uint32_t kPolynomial = 0xEDB88320; // CRC-32 (zlib), reflected
    uint32_t crc = 0xFFFFFFFF;
    for (uint8_t byte : data)
    {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) != 0 ? kPolynomial : 0);
    }
    return ~crc;
}

} // namespace example
