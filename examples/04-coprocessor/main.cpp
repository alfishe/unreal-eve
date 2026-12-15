// unreal-eve - example 04: the coprocessor.
//
// Commands go through REG_CMDB_WRITE into the command ring; the coprocessor runs them as
// the chip's time advances. Shown here:
//   - CMD_INFLATE unpacks a zlib stream into RAM_G, CMD_GETPTR reports where it ended and
//     CMD_MEMCRC checks the result against the host's own CRC-32;
//   - CMD_MEMSET fills memory;
//   - the matrix commands (CMD_LOADIDENTITY, CMD_TRANSLATE, CMD_ROTATE, CMD_SETMATRIX)
//     rotate a bitmap about its centre;
//   - with the FT81x ROM image ($EVE_ROM_PATH): CMD_GRADIENT, CMD_TEXT and CMD_NUMBER;
//   - a coprocessor fault (an invalid zlib stream) and the recovery sequence.
// Writes coprocessor.bmp.
#include "bmp.h"
#include "ft812.h"
#include "host.h"
#include "stored_zlib.h"

#include <cstdio>
#include <vector>

using namespace ft812;

namespace
{

constexpr uint32_t kFull = 255;

// The image: 64 x 64 L8 concentric rings, inflated into RAM_G.
constexpr uint32_t kImageSize = 64;
constexpr uint32_t kImageBytes = kImageSize * kImageSize;
constexpr uint32_t kRingPeriod = 8; // pixels from one ring to the next
constexpr uint32_t kImageAddress = RAM_G;
// The filled block: CMD_MEMSET after the image.
constexpr uint32_t kFillAddress = kImageAddress + kImageBytes;
constexpr uint32_t kFillBytes = 4096;
constexpr uint8_t kFillValue = 0xA5;

// The rotated copy: drawn in a box large enough for its corners, about the box centre.
constexpr uint32_t kHandle = 0;
constexpr uint32_t kBox = 96;
constexpr uint32_t kBoxX = 60, kBoxY = 60;
constexpr uint32_t kRotateDegrees = 30;
constexpr uint32_t kDegreesPerTurn = 360;
constexpr uint32_t kTint = 0xFFC000;

// Text and numbers (with the ROM image only).
constexpr uint32_t kFont = 28;                    // a ROM font
constexpr int32_t kTextX = 220, kTextY = 80, kNumberY = 130;
constexpr int32_t kGradientX0 = 0, kGradientY0 = 300, kGradientX1 = 640, kGradientY1 = 480;
constexpr uint32_t kGradientFrom = 0x000080, kGradientTo = 0x00C0C0;

// A command that returns one result word: run it, read the word back from the ring.
uint32_t CommandResult(example::Host& host, const std::vector<uint32_t>& words, uint32_t resultIndex)
{
    const uint32_t start = host.RingOffset();
    host.Command(words);
    host.WaitIdle();
    return host.RingWord(start + resultIndex * example::kWordBytes);
}

bool Check(const char* what, bool ok)
{
    std::printf("%-40s %s\n", what, ok ? "ok" : "FAILED");
    return ok;
}

} // namespace

int main()
{
    const std::vector<uint8_t> rom = example::LoadRom(nullptr);
    example::Host host(&rom);
    host.Boot();
    host.EnableOutput();
    std::printf("ROM image: %s\n", rom.empty() ? "none: no gradient or text" : "loaded");
    bool ok = true;

    // --- Memory commands -------------------------------------------------------------------
    std::vector<uint8_t> image(kImageBytes);
    const int32_t centre = static_cast<int32_t>(kImageSize / 2);
    for (uint32_t y = 0; y < kImageSize; ++y)
        for (uint32_t x = 0; x < kImageSize; ++x)
        {
            const int32_t dx = static_cast<int32_t>(x) - centre, dy = static_cast<int32_t>(y) - centre;
            const uint32_t r2 = static_cast<uint32_t>(dx * dx + dy * dy);
            uint32_t r = 0;
            while ((r + 1) * (r + 1) <= r2)
                ++r;
            image[y * kImageSize + x] = (r / (kRingPeriod / 2)) % 2 == 0 ? static_cast<uint8_t>(kFull) : 0;
        }
    uint32_t end = kImageAddress + kImageBytes;
    if (EveBuiltinInflate() != nullptr)
    {
        host.CommandBytes(example::WithData({CMD_INFLATE, kImageAddress}, example::ZlibStored(image)));
        // CMD_GETPTR: the first address after the inflated data (result in word 1).
        end = CommandResult(host, {CMD_GETPTR, 0}, 1);
        ok &= Check("CMD_INFLATE end (CMD_GETPTR)", end == kImageAddress + kImageBytes);
    }
    else
    {
        // Built without the inflater (EVE_DECODER_INFLATE=EXTERNAL): the plain bytes.
        std::printf("no built-in inflater: CMD_MEMWRITE instead of CMD_INFLATE\n");
        host.CommandBytes(example::WithData({CMD_MEMWRITE, kImageAddress, kImageBytes}, image));
    }
    // CMD_MEMCRC ptr, num, result (word 3).
    const uint32_t crc = CommandResult(host, {CMD_MEMCRC, kImageAddress, kImageBytes, 0}, 3);
    ok &= Check("CMD_MEMCRC of the inflated image", crc == example::Crc32(image));

    host.Command({CMD_MEMSET, kFillAddress, kFillValue, kFillBytes});
    const uint32_t fillCrc = CommandResult(host, {CMD_MEMCRC, kFillAddress, kFillBytes, 0}, 3);
    ok &= Check("CMD_MEMSET then CMD_MEMCRC", fillCrc == example::Crc32(std::vector<uint8_t>(kFillBytes, kFillValue)));

    // --- A display list built by the coprocessor ---------------------------------------------
    // Display list words in the ring are copied to the list under construction; commands
    // add their own words (CMD_SETMATRIX: the BITMAP_TRANSFORM words, CMD_TEXT: glyphs).
    const int32_t half = static_cast<int32_t>(kBox / 2) * kFixedOne;
    const int32_t imageHalf = static_cast<int32_t>(kImageSize / 2) * kFixedOne;
    const uint32_t angle = kRotateDegrees * kAngleTurn / kDegreesPerTurn;
    std::vector<uint32_t> cmd = {CMD_DLSTART, CLEAR_COLOR_RGB(0, 0, 0), CLEAR(1, 1, 1)};
    if (!rom.empty())
        cmd.insert(cmd.end(), {CMD_GRADIENT, PAIR(kGradientX0, kGradientY0), kGradientFrom,
                               PAIR(kGradientX1, kGradientY1), kGradientTo});
    cmd.insert(cmd.end(), {
        BITMAP_HANDLE(kHandle), BITMAP_SOURCE(kImageAddress), BITMAP_LAYOUT(L8, kImageSize, kImageSize),
        BITMAP_SIZE(BILINEAR, BORDER, BORDER, kBox, kBox),
        // The matrix commands describe how the image moves on the screen (the coprocessor
        // writes the inverse into BITMAP_TRANSFORM): the last command applies first. Here:
        // image centre to the origin, rotate, origin to the box centre.
        SAVE_CONTEXT(),
        CMD_LOADIDENTITY,
        CMD_TRANSLATE, static_cast<uint32_t>(half), static_cast<uint32_t>(half),
        CMD_ROTATE, angle,
        CMD_TRANSLATE, static_cast<uint32_t>(-imageHalf), static_cast<uint32_t>(-imageHalf),
        CMD_SETMATRIX,
        COLOR_RGB(kTint >> 16, (kTint >> 8) & 0xFF, kTint & 0xFF),
        BEGIN(BITMAPS), VERTEX2II(kBoxX, kBoxY, kHandle), END(),
        // The transform is graphics state: restored, so the glyphs below are not rotated.
        RESTORE_CONTEXT(),
        COLOR_RGB(kFull, kFull, kFull),
    });
    host.Command(cmd);
    if (!rom.empty())
    {
        host.CommandBytes(example::WithString({CMD_TEXT, PAIR(kTextX, kTextY), PAIR(static_cast<int32_t>(kFont), 0)},
                                         "Hello from the coprocessor"));
        host.Command({CMD_NUMBER, PAIR(kTextX, kNumberY), PAIR(static_cast<int32_t>(kFont), 0), end});
    }
    host.Command({DISPLAY(), CMD_SWAP});
    host.WaitIdle();
    host.NextFrame(); // the swap
    host.NextFrame(); // a frame drawn with the new list
    example::WriteBmp("coprocessor.bmp", host.Frame(), host.Width(), host.Height());

    // The box centre shows the image centre: inside the innermost ring, the tint (bilinear
    // filtering and the blend leave it a few steps off).
    constexpr uint32_t kFilterTolerance = 8;
    ok &= Check("rotated bitmap centre", example::Near(host.Pixel(kBoxX + kBox / 2, kBoxY + kBox / 2), kTint, kFilterTolerance));
    if (!rom.empty())
    {
        // White glyph pixels on the gradient.
        constexpr uint32_t kWhite = 0xFFFFFF;
        bool textDrawn = false;
        for (uint32_t x = kTextX; x < host.Width() && !textDrawn; ++x)
            for (uint32_t y = kTextY; y < kNumberY && !textDrawn; ++y)
                textDrawn = host.Pixel(x, y) == kWhite;
        ok &= Check("CMD_TEXT drew glyphs", textDrawn);
    }

    // --- Fault and recovery --------------------------------------------------------------
    // An invalid zlib stream faults the coprocessor: REG_CMD_READ reads 0xFFF and the ring
    // stops. Written directly: Host::Command treats a fault as an error.
    const uint32_t bad[] = {CMD_INFLATE, kImageAddress, 0xFFFFFFFF, 0xFFFFFFFF};
    for (uint32_t word : bad)
        host.Write32(REG_CMDB_WRITE, word);
    host.WaitFor([&] { return host.Read16(REG_CMD_READ) == CMD_READ_FAULT; }, "no fault");
    std::printf("fault: %s\n", host.FaultReason().c_str());
    ok &= Check("REG_CMD_READ = 0xFFF after the fault", host.Read16(REG_CMD_READ) == CMD_READ_FAULT);
    // Recovery: hold the coprocessor in reset, empty the ring, release it.
    host.Write8(REG_CPURESET, CPURESET_COPRO);
    host.Write16(REG_CMD_READ, 0);
    host.Write16(REG_CMD_WRITE, 0);
    host.Write16(REG_CMD_DL, 0);
    host.Write8(REG_CPURESET, 0);
    host.WaitIdle();
    const uint32_t again = CommandResult(host, {CMD_MEMCRC, kImageAddress, kImageBytes, 0}, 3);
    ok &= Check("commands run again after the recovery", again == crc);

    std::printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
