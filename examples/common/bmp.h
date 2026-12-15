// unreal-eve examples - writes an ARGB8888 frame as a 24-bit BMP file. Fails the program
// when the file cannot be written.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

namespace example
{

inline void WriteBmp(const char* path, const std::vector<uint32_t>& pixels, uint32_t width, uint32_t height)
{
    constexpr uint32_t kFileHeaderBytes = 14, kInfoHeaderBytes = 40;
    constexpr uint32_t kBytesPerPixel = 3, kRowAlign = 4, kBitsPerPixel = 24;
    constexpr uint16_t kPlanes = 1;
    constexpr int32_t kPixelsPerMetre = 2835; // 72 dpi
    const uint32_t rowBytes = (width * kBytesPerPixel + kRowAlign - 1) / kRowAlign * kRowAlign;
    const uint32_t imageBytes = rowBytes * height;
    const uint32_t offset = kFileHeaderBytes + kInfoHeaderBytes;

    std::vector<uint8_t> file;
    auto put16 = [&](uint32_t v) { file.push_back(static_cast<uint8_t>(v)); file.push_back(static_cast<uint8_t>(v >> 8)); };
    auto put32 = [&](uint32_t v) { put16(v & 0xFFFF); put16(v >> 16); };
    file.push_back('B');
    file.push_back('M');
    put32(offset + imageBytes);
    put32(0); // reserved
    put32(offset);
    put32(kInfoHeaderBytes);
    put32(width);
    put32(height); // positive: rows bottom-up
    put16(kPlanes);
    put16(kBitsPerPixel);
    put32(0); // no compression
    put32(imageBytes);
    put32(static_cast<uint32_t>(kPixelsPerMetre));
    put32(static_cast<uint32_t>(kPixelsPerMetre));
    put32(0); // palette colors
    put32(0); // important colors
    for (uint32_t row = height; row-- > 0;)
    {
        const size_t start = file.size();
        for (uint32_t x = 0; x < width; ++x)
        {
            const uint32_t p = pixels[static_cast<size_t>(row) * width + x];
            file.push_back(static_cast<uint8_t>(p));       // blue
            file.push_back(static_cast<uint8_t>(p >> 8));  // green
            file.push_back(static_cast<uint8_t>(p >> 16)); // red
        }
        file.resize(start + rowBytes, 0);
    }

    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
    out.close();
    if (!out)
    {
        std::fprintf(stderr, "error: cannot write %s\n", path);
        std::exit(1);
    }
    std::printf("wrote %s (%u x %u)\n", path, width, height);
}

} // namespace example
