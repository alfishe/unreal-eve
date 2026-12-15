// unreal-eve - example 03: bitmaps in RAM_G.
//
// The host writes three images into graphics memory over SPI - an RGB565 checkerboard,
// a PALETTED565 image with its palette and an L8 alpha mask - and one display list draws
// them: at 1:1, enlarged twice with NEAREST and with BILINEAR filtering (BITMAP_TRANSFORM),
// tiled with REPEAT wrapping, through the palette, and the mask tinted by COLOR_RGB.
// Writes bitmaps.bmp and checks a pixel of each.
#include "bmp.h"
#include "ft812.h"
#include "host.h"

#include <cstdio>
#include <vector>

using namespace ft812;

namespace
{

constexpr uint32_t kFull = 255;

// The checkerboard: 64 x 64 RGB565, squares of 8 pixels.
constexpr uint32_t kCheckSize = 64, kCheckSquare = 8, kRgb565Bytes = 2;
constexpr uint16_t kRgb565Red = 0xF800, kRgb565White = 0xFFFF;
constexpr uint32_t kCheckAddress = RAM_G;
// The paletted image: 64 x 64 indices, a palette of 256 RGB565 entries.
constexpr uint32_t kPalSize = 64, kPaletteEntries = 256;
constexpr uint32_t kPalAddress = kCheckAddress + kCheckSize * kCheckSize * kRgb565Bytes;
constexpr uint32_t kPaletteAddress = kPalAddress + kPalSize * kPalSize;
// The mask: 64 x 64 L8, a horizontal alpha ramp.
constexpr uint32_t kMaskSize = 64;
constexpr uint32_t kMaskAddress = kPaletteAddress + kPaletteEntries * kRgb565Bytes;

constexpr uint32_t kHandleCheck = 0, kHandlePal = 1, kHandleMask = 2, kHandleBig = 3, kHandleTile = 4;
constexpr uint32_t kZoom = 2;                     // enlargement of the transformed copies
constexpr uint32_t kTileWidth = 200, kTileHeight = 120; // the REPEAT area

// Where each copy goes (top-left corners, whole pixels).
constexpr uint32_t kOneX = 20, kOneY = 20;
constexpr uint32_t kNearestX = 120, kNearestY = 20;
constexpr uint32_t kBilinearX = 280, kBilinearY = 20;
constexpr uint32_t kTileX = 20, kTileY = 200;
constexpr uint32_t kPalX = 280, kPalY = 200;
constexpr uint32_t kMaskX = 400, kMaskY = 200;
constexpr uint32_t kTint = 0x00C0FF; // the mask's color

constexpr uint32_t kBackground = 0x000000;
constexpr uint32_t kRgb565Tolerance = 8; // 5 / 6 bit channels widened to 8 bits

std::vector<uint8_t> Checkerboard()
{
    std::vector<uint8_t> image;
    for (uint32_t y = 0; y < kCheckSize; ++y)
        for (uint32_t x = 0; x < kCheckSize; ++x)
        {
            const uint16_t texel = ((x / kCheckSquare + y / kCheckSquare) % 2) != 0 ? kRgb565White : kRgb565Red;
            image.push_back(static_cast<uint8_t>(texel));
            image.push_back(static_cast<uint8_t>(texel >> 8));
        }
    return image;
}

// RGB565 from 8-bit channels.
uint16_t Rgb565(uint32_t r, uint32_t g, uint32_t b)
{
    constexpr uint32_t kRedShift = 11, kGreenShift = 5, kDrop5 = 3, kDrop6 = 2;
    return static_cast<uint16_t>(((r >> kDrop5) << kRedShift) | ((g >> kDrop6) << kGreenShift) | (b >> kDrop5));
}

int failures = 0;

void Expect(const example::Host& host, const char* what, uint32_t x, uint32_t y, uint32_t expected,
            uint32_t tolerance)
{
    const uint32_t got = host.Pixel(x, y);
    const bool ok = example::Near(got, expected, tolerance);
    std::printf("%-24s (%3u, %3u): %06X %s\n", what, x, y, got, ok ? "ok" : "UNEXPECTED");
    failures += ok ? 0 : 1;
}

} // namespace

int main()
{
    example::Host host;
    host.Boot();
    host.EnableOutput();

    // --- Images into RAM_G -------------------------------------------------------------------
    const std::vector<uint8_t> check = Checkerboard();
    host.Write(kCheckAddress, check.data(), check.size());

    // Paletted: the index grows along both axes; the palette runs from blue to yellow.
    std::vector<uint8_t> indices;
    for (uint32_t y = 0; y < kPalSize; ++y)
        for (uint32_t x = 0; x < kPalSize; ++x)
            indices.push_back(static_cast<uint8_t>((x + y) * (kPaletteEntries - 1) / (2 * (kPalSize - 1))));
    host.Write(kPalAddress, indices.data(), indices.size());
    std::vector<uint8_t> palette;
    for (uint32_t i = 0; i < kPaletteEntries; ++i)
    {
        const uint16_t entry = Rgb565(i, i, kFull - i);
        palette.push_back(static_cast<uint8_t>(entry));
        palette.push_back(static_cast<uint8_t>(entry >> 8));
    }
    host.Write(kPaletteAddress, palette.data(), palette.size());

    // Mask: alpha rises from left to right.
    std::vector<uint8_t> mask;
    for (uint32_t y = 0; y < kMaskSize; ++y)
        for (uint32_t x = 0; x < kMaskSize; ++x)
            mask.push_back(static_cast<uint8_t>(x * kFull / (kMaskSize - 1)));
    host.Write(kMaskAddress, mask.data(), mask.size());

    // --- Display list ----------------------------------------------------------------------
    const uint32_t big = kCheckSize * kZoom;
    const int32_t shrink = kTransformOne / static_cast<int32_t>(kZoom); // texels per pixel, 8.8
    std::vector<uint32_t> dl = {
        CLEAR_COLOR_RGB(0, 0, 0), CLEAR(1, 1, 1),
        // Handle 0: the checkerboard as stored.
        BITMAP_HANDLE(kHandleCheck), BITMAP_SOURCE(kCheckAddress),
        BITMAP_LAYOUT(RGB565, kCheckSize * kRgb565Bytes, kCheckSize),
        BITMAP_SIZE(NEAREST, BORDER, BORDER, kCheckSize, kCheckSize),
        // Handle 3: the same texels over a twice larger area.
        BITMAP_HANDLE(kHandleBig), BITMAP_SOURCE(kCheckAddress),
        BITMAP_LAYOUT(RGB565, kCheckSize * kRgb565Bytes, kCheckSize),
        BITMAP_SIZE(NEAREST, BORDER, BORDER, big, big),
        // Handle 4: the same texels repeated over a larger area.
        BITMAP_HANDLE(kHandleTile), BITMAP_SOURCE(kCheckAddress),
        BITMAP_LAYOUT(RGB565, kCheckSize * kRgb565Bytes, kCheckSize),
        BITMAP_SIZE(NEAREST, REPEAT, REPEAT, kTileWidth, kTileHeight),
        // Handle 1: indices; PALETTE_SOURCE names the palette.
        BITMAP_HANDLE(kHandlePal), BITMAP_SOURCE(kPalAddress), BITMAP_LAYOUT(PALETTED565, kPalSize, kPalSize),
        BITMAP_SIZE(NEAREST, BORDER, BORDER, kPalSize, kPalSize),
        // Handle 2: the mask.
        BITMAP_HANDLE(kHandleMask), BITMAP_SOURCE(kMaskAddress), BITMAP_LAYOUT(L8, kMaskSize, kMaskSize),
        BITMAP_SIZE(NEAREST, BORDER, BORDER, kMaskSize, kMaskSize),

        BEGIN(BITMAPS),
        VERTEX2II(kOneX, kOneY, kHandleCheck),
        VERTEX2II(kTileX, kTileY, kHandleTile),
        // The transform maps screen pixels to texels: A = E = 0.5 enlarges twice.
        BITMAP_TRANSFORM_A(shrink), BITMAP_TRANSFORM_E(shrink),
        VERTEX2II(kNearestX, kNearestY, kHandleBig),
        BITMAP_HANDLE(kHandleBig), BITMAP_SIZE(BILINEAR, BORDER, BORDER, big, big),
        VERTEX2II(kBilinearX, kBilinearY, kHandleBig),
        BITMAP_TRANSFORM_A(kTransformOne), BITMAP_TRANSFORM_E(kTransformOne),
        PALETTE_SOURCE(kPaletteAddress),
        VERTEX2II(kPalX, kPalY, kHandlePal),
        COLOR_RGB(kTint >> 16, (kTint >> 8) & 0xFF, kTint & 0xFF),
        VERTEX2II(kMaskX, kMaskY, kHandleMask),
        END(), DISPLAY()};
    host.ShowDisplayList(dl);
    example::WriteBmp("bitmaps.bmp", host.Frame(), host.Width(), host.Height());

    // --- Checks ------------------------------------------------------------------------------
    constexpr uint32_t kRed = 0xFF0000, kWhite = 0xFFFFFF;
    const uint32_t half = kCheckSquare / 2;
    Expect(host, "1:1 first square", kOneX + half, kOneY + half, kRed, kRgb565Tolerance);
    Expect(host, "1:1 second square", kOneX + kCheckSquare + half, kOneY + half, kWhite, kRgb565Tolerance);
    // Enlarged: a square is kZoom times wider.
    Expect(host, "NEAREST x2", kNearestX + kCheckSquare * kZoom + half, kNearestY + half, kWhite, kRgb565Tolerance);
    // BILINEAR: the pixel just before a square edge samples between a red and a white
    // texel, the filter mixes them (NEAREST would give pure red).
    const uint32_t edgeX = kBilinearX + kCheckSquare * kZoom - 1;
    const uint32_t edge = host.Pixel(edgeX, kBilinearY + half);
    const bool mixed = ((edge >> 8) & 0xFF) > 0 && ((edge >> 8) & 0xFF) < kFull;
    std::printf("%-24s (%3u, %3u): %06X %s\n", "BILINEAR edge", edgeX, kBilinearY + half,
                edge, mixed ? "ok" : "UNEXPECTED");
    failures += mixed ? 0 : 1;
    // REPEAT: the pattern continues past the bitmap's own width.
    Expect(host, "REPEAT past the width", kTileX + kCheckSize + half, kTileY + half, kRed, kRgb565Tolerance);
    Expect(host, "past the REPEAT area", kTileX + kTileWidth + half, kTileY + half, kBackground, 0);
    // Paletted: index 0 (blue) at the top-left corner.
    constexpr uint32_t kBlue = 0x0000FF;
    Expect(host, "palette entry 0", kPalX, kPalY, kBlue, kRgb565Tolerance);
    // Mask: transparent on the left, the tint on the right.
    Expect(host, "mask left", kMaskX, kMaskY + half, kBackground, 0);
    Expect(host, "mask right", kMaskX + kMaskSize - 1, kMaskY + half, kTint, 1);
    std::printf("%s\n", failures == 0 ? "ok" : "unexpected pixels");
    return failures == 0 ? 0 : 1;
}
