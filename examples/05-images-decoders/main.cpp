// unreal-eve - example 05: CMD_LOADIMAGE and decoders.
//
// The host builds a small PNG file in memory and sends it after CMD_LOADIMAGE. The
// coprocessor checks it as the chip would, decodes it into RAM_G as RGB565 and appends
// the bitmap setup to the display list. It runs twice:
//   1. with the library's built-in PNG decoder;
//   2. with a decoder supplied by the host through EveConfig.decoders - here a wrapper
//      that counts the calls and hands them to the built-in one; a host would put its own
//      PNG / JPEG / zlib code (or a platform decoder) behind the same interface.
// Writes loadimage.bmp.
#include "bmp.h"
#include "ft812.h"
#include "host.h"
#include "stored_zlib.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace ft812;

namespace
{

constexpr uint32_t kFull = 255;

// The PNG: 96 x 64 truecolor, four colored quarters.
constexpr uint32_t kWidth = 96, kHeight = 64;
constexpr uint32_t kQuarters = 4;
constexpr uint32_t kQuarterColors[kQuarters] = {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF};
constexpr uint32_t kImageAddress = RAM_G;
constexpr uint32_t kDrawX = 100, kDrawY = 100;
constexpr uint32_t kRgb565Tolerance = 8; // 5 / 6 bit channels widened back to 8 bits

uint32_t QuarterColor(uint32_t x, uint32_t y)
{
    return kQuarterColors[(y >= kHeight / 2 ? 2 : 0) + (x >= kWidth / 2 ? 1 : 0)];
}

void PutBe32(std::vector<uint8_t>& out, uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<uint8_t>(value >> shift));
}

void Chunk(std::vector<uint8_t>& png, const char* type, const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> body(type, type + 4);
    body.insert(body.end(), data.begin(), data.end());
    PutBe32(png, static_cast<uint32_t>(data.size()));
    png.insert(png.end(), body.begin(), body.end());
    PutBe32(png, example::Crc32(body)); // over the type and the data
}

// A PNG file: signature, IHDR, one IDAT (zlib of the rows, each with filter type 0), IEND.
std::vector<uint8_t> MakePng()
{
    constexpr uint8_t kSignature[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    constexpr uint8_t kBitDepth = 8, kColorTruecolor = 2, kFilterNone = 0;
    std::vector<uint8_t> png(std::begin(kSignature), std::end(kSignature));
    std::vector<uint8_t> header;
    PutBe32(header, kWidth);
    PutBe32(header, kHeight);
    header.insert(header.end(), {kBitDepth, kColorTruecolor, 0, 0, 0}); // compression, filter, interlace
    Chunk(png, "IHDR", header);
    std::vector<uint8_t> rows;
    for (uint32_t y = 0; y < kHeight; ++y)
    {
        rows.push_back(kFilterNone);
        for (uint32_t x = 0; x < kWidth; ++x)
        {
            const uint32_t c = QuarterColor(x, y);
            rows.insert(rows.end(), {static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c)});
        }
    }
    Chunk(png, "IDAT", example::ZlibStored(rows));
    Chunk(png, "IEND", {});
    return png;
}

// --- The host's decoder: counts calls, forwards to the built-in one ---------------------

struct Counter
{
    const EveImageDecoder* inner;
    int probes = 0, decodes = 0;
};

EveDecodeStatus CountingProbe(void* user, const uint8_t* data, size_t size, EveImageInfo* info)
{
    Counter& c = *static_cast<Counter*>(user);
    ++c.probes;
    const EveDecodeStatus status = c.inner->Probe(c.inner->user, data, size, info);
    if (status == EVE_DECODE_OK)
        std::printf("  host decoder: probe %u x %u, layout %d, bit depth %u\n", info->width, info->height,
                    static_cast<int>(info->layout), info->bitDepth);
    return status;
}

EveDecodeStatus CountingDecode(void* user, const uint8_t* data, size_t size, uint8_t* pixels, size_t pixelsSize,
                               uint32_t* palette, size_t paletteEntries)
{
    Counter& c = *static_cast<Counter*>(user);
    ++c.decodes;
    return c.inner->Decode(c.inner->user, data, size, pixels, pixelsSize, palette, paletteEntries);
}

// Load the PNG, draw it, check its four quarters.
bool Run(const char* title, const EveDecoders* decoders, const std::vector<uint8_t>& png, bool writePicture)
{
    std::printf("%s\n", title);
    example::Host host(nullptr, decoders);
    host.Boot();
    host.EnableOutput();
    // CMD_LOADIMAGE ptr, options, then the file: the coprocessor decodes it to RAM_G and
    // appends BITMAP_SOURCE / LAYOUT / SIZE for the current handle to the display list.
    host.Command({CMD_DLSTART, CLEAR_COLOR_RGB(0, 0, 0), CLEAR(1, 1, 1)});
    host.CommandBytes(example::WithData({CMD_LOADIMAGE, kImageAddress, 0}, png));
    host.Command({COLOR_RGB(kFull, kFull, kFull), BEGIN(BITMAPS), VERTEX2II(kDrawX, kDrawY), END(), DISPLAY(), CMD_SWAP});
    host.WaitIdle();
    host.NextFrame();
    host.NextFrame();
    if (writePicture)
        example::WriteBmp("loadimage.bmp", host.Frame(), host.Width(), host.Height());

    bool ok = true;
    const uint32_t qx = kWidth / 4, qy = kHeight / 4; // the middle of the top-left quarter
    for (uint32_t q = 0; q < kQuarters; ++q)
    {
        const uint32_t x = (q % 2) * (kWidth / 2) + qx, y = (q / 2) * (kHeight / 2) + qy;
        const uint32_t got = host.Pixel(kDrawX + x, kDrawY + y);
        const bool match = example::Near(got, QuarterColor(x, y), kRgb565Tolerance);
        std::printf("  quarter %u: %06X %s\n", q, got, match ? "ok" : "UNEXPECTED");
        ok &= match;
    }
    return ok;
}

} // namespace

int main()
{
    if (EveBuiltinPng() == nullptr)
    {
        std::printf("built without the PNG decoder (EVE_DECODER_PNG=EXTERNAL): nothing to show\n");
        return 0;
    }
    const std::vector<uint8_t> png = MakePng();
    std::printf("PNG file: %zu bytes\n", png.size());

    bool ok = Run("built-in decoder", nullptr, png, true);

    Counter counter{EveBuiltinPng()};
    const EveImageDecoder hostPng = {CountingProbe, CountingDecode, &counter};
    EveDecoders decoders{};
    decoders.structSize = sizeof(decoders);
    decoders.png = &hostPng;
    // Inflate and JPEG as before: built in (NULL), or the stand-ins of a build without them.
    decoders.inflate = example::MissingDecoders()->inflate;
    decoders.jpeg = example::MissingDecoders()->jpeg;
    ok &= Run("host decoder", &decoders, png, false);
    std::printf("  host decoder calls: %d probe, %d decode\n", counter.probes, counter.decodes);
    ok &= counter.probes > 0 && counter.decodes > 0;

    std::printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
