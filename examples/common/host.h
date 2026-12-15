// unreal-eve examples - a small host around the library: the SPI transactions a
// microcontroller would make, the boot sequence, a frame buffer, the coprocessor ring and
// the run-until-frame loop. Every example builds on it; each call is a few lines over the
// C API, so it also shows how to drive the chip from your own host.
#pragma once

#include "eve/eve.h"
#include "ft812.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace example
{

// A display mode: the system clock multiplier, the pixel clock divider and the line and
// frame timing in pixels / lines (front porch, sync, back porch, visible).
struct Mode
{
    const char* name;
    uint8_t clockMultiplier; // system clock = external clock x this
    uint8_t pclkDivider;     // pixel clock = system clock / this
    uint16_t hFrontPorch, hSync, hBackPorch, hVisible;
    uint16_t vFrontPorch, vSync, vBackPorch, vVisible;
};

constexpr uint32_t kExternalClockHz = 8000000; // the crystal on the board
// 640 x 480 at 57 Hz: 48 MHz system clock, 24 MHz pixel clock.
constexpr Mode kMode640x480 = {"640 x 480, 57 Hz", 6, 2, 16, 96, 48, 640, 11, 2, 31, 480};
// The PLL range bits the boards set with CLKSEL.
constexpr uint8_t kClkSelRange = 1;

constexpr uint64_t kPollClocks = 1000;         // system clocks between two register polls
constexpr int kMaxPolls = 100000;              // polls before a wait gives up
constexpr uint32_t kWordBytes = 4;
constexpr uint32_t kRgbMask = 0xFFFFFF;

// Decoders for a build without the built-in ones (EVE_DECODER_* = EXTERNAL) whose host
// does not need them: every stream or image is refused, and the coprocessor faults as it
// does on invalid data. A host that loads images passes real decoders instead.
inline void RefuseBegin(void*, void*) {}
inline EveDecodeStatus RefuseRun(void*, void*, const uint8_t*, size_t, size_t*, uint8_t*, size_t, size_t*)
{
    return EVE_DECODE_ERROR;
}
inline EveDecodeStatus RefuseProbe(void*, const uint8_t*, size_t, EveImageInfo*) { return EVE_DECODE_ERROR; }
inline EveDecodeStatus RefuseDecode(void*, const uint8_t*, size_t, uint8_t*, size_t, uint32_t*, size_t)
{
    return EVE_DECODE_ERROR;
}
constexpr size_t kRefuseStateBytes = 16;
inline const EveDecoders* MissingDecoders()
{
    static const EveInflateDecoder inflate = {kRefuseStateBytes, 1, RefuseBegin, RefuseRun, nullptr};
    static const EveImageDecoder image = {RefuseProbe, RefuseDecode, nullptr};
    static const EveDecoders decoders = {sizeof(EveDecoders), EveBuiltinInflate() != nullptr ? nullptr : &inflate,
                                         EveBuiltinPng() != nullptr ? nullptr : &image,
                                         EveBuiltinJpeg() != nullptr ? nullptr : &image};
    return &decoders;
}

class Host
{
public:
    // A chip with an optional ROM image (fonts) and optional host decoders (none: the
    // built-in ones, refusing stand-ins for those not built in).
    explicit Host(const std::vector<uint8_t>* rom = nullptr, const EveDecoders* decoders = nullptr)
    {
        EveConfig config{};
        config.structSize = sizeof(config);
        config.model = EVE_MODEL_FT812;
        config.externalClockHz = kExternalClockHz;
        if (rom != nullptr && !rom->empty())
        {
            config.romImage = rom->data();
            config.romImageSize = rom->size();
        }
        config.decoders = decoders != nullptr ? decoders : MissingDecoders();
        chip_ = EveCreate(&config);
        if (chip_ == nullptr)
            Fail(std::string("EveCreate failed: ") + EveLastError());
    }
    ~Host() { EveDestroy(chip_); }
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    EveChip* chip() const { return chip_; }

    [[noreturn]] static void Fail(const std::string& what)
    {
        std::fprintf(stderr, "error: %s\n", what.c_str());
        std::exit(1);
    }

    // --- Bus: one SPI transaction per call ------------------------------------------------

    void HostCommand(uint8_t command, uint8_t parameter = 0)
    {
        EveSelect(chip_, 1);
        EveExchange(chip_, command);
        EveExchange(chip_, parameter);
        EveExchange(chip_, 0);
        EveSelect(chip_, 0);
    }

    void Write(uint32_t address, const uint8_t* data, size_t size)
    {
        EveSelect(chip_, 1);
        EveExchange(chip_, static_cast<uint8_t>(ft812::SPI_WRITE | ((address >> 16) & ft812::SPI_ADDRESS_HIGH)));
        EveExchange(chip_, static_cast<uint8_t>(address >> 8));
        EveExchange(chip_, static_cast<uint8_t>(address));
        for (size_t i = 0; i < size; ++i)
            EveExchange(chip_, data[i]);
        EveSelect(chip_, 0);
    }

    void Read(uint32_t address, uint8_t* data, size_t size)
    {
        EveSelect(chip_, 1);
        EveExchange(chip_, static_cast<uint8_t>((address >> 16) & ft812::SPI_ADDRESS_HIGH));
        EveExchange(chip_, static_cast<uint8_t>(address >> 8));
        EveExchange(chip_, static_cast<uint8_t>(address));
        EveExchange(chip_, 0); // dummy byte
        for (size_t i = 0; i < size; ++i)
            data[i] = EveExchange(chip_, 0);
        EveSelect(chip_, 0);
    }

    void Write8(uint32_t address, uint8_t value) { Write(address, &value, 1); }
    void Write16(uint32_t address, uint16_t value)
    {
        const uint8_t bytes[] = {static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8)};
        Write(address, bytes, sizeof(bytes));
    }
    void Write32(uint32_t address, uint32_t value)
    {
        const std::vector<uint8_t> bytes = Bytes({value});
        Write(address, bytes.data(), bytes.size());
    }
    uint8_t Read8(uint32_t address)
    {
        uint8_t value = 0;
        Read(address, &value, 1);
        return value;
    }
    uint16_t Read16(uint32_t address)
    {
        uint8_t b[2] = {};
        Read(address, b, sizeof(b));
        return static_cast<uint16_t>(b[0] | (b[1] << 8));
    }
    uint32_t Read32(uint32_t address)
    {
        uint8_t b[4] = {};
        Read(address, b, sizeof(b));
        return static_cast<uint32_t>(b[0]) | (static_cast<uint32_t>(b[1]) << 8) |
               (static_cast<uint32_t>(b[2]) << 16) | (static_cast<uint32_t>(b[3]) << 24);
    }

    // Little-endian bytes of 32-bit words, as the chip takes them.
    static std::vector<uint8_t> Bytes(const std::vector<uint32_t>& words)
    {
        std::vector<uint8_t> bytes;
        for (uint32_t w : words)
            for (uint32_t i = 0; i < kWordBytes; ++i)
                bytes.push_back(static_cast<uint8_t>(w >> (8 * i)));
        return bytes;
    }

    // --- Boot -------------------------------------------------------------------------------

    // The usual FT81x start: external clock, multiplier, ACTIVE, wait for REG_ID and for the
    // engines to leave reset, then the scan timing, a first display list and the pixel
    // clock last (the picture starts with it). INT_N reports display list swaps.
    void Boot(const Mode& mode = kMode640x480)
    {
        HostCommand(ft812::HOST_CLKEXT);
        HostCommand(ft812::HOST_CLKSEL,
                    static_cast<uint8_t>(mode.clockMultiplier | (kClkSelRange << ft812::CLKSEL_RANGE_SHIFT)));
        HostCommand(ft812::HOST_ACTIVE);
        WaitFor([&] { return Read8(ft812::REG_ID) == ft812::REG_ID_VALUE; }, "REG_ID never read 0x7C");
        WaitFor([&] { return Read8(ft812::REG_CPURESET) == 0; }, "the engines never left reset");

        const uint16_t hBlank = static_cast<uint16_t>(mode.hFrontPorch + mode.hSync + mode.hBackPorch);
        const uint16_t vBlank = static_cast<uint16_t>(mode.vFrontPorch + mode.vSync + mode.vBackPorch);
        Write16(ft812::REG_HCYCLE, static_cast<uint16_t>(hBlank + mode.hVisible));
        Write16(ft812::REG_HOFFSET, hBlank);
        Write16(ft812::REG_HSYNC0, mode.hFrontPorch);
        Write16(ft812::REG_HSYNC1, static_cast<uint16_t>(mode.hFrontPorch + mode.hSync));
        Write16(ft812::REG_VCYCLE, static_cast<uint16_t>(vBlank + mode.vVisible));
        Write16(ft812::REG_VOFFSET, static_cast<uint16_t>(vBlank - 1));
        Write16(ft812::REG_VSYNC0, static_cast<uint16_t>(mode.vFrontPorch - 1));
        Write16(ft812::REG_VSYNC1, static_cast<uint16_t>(mode.vFrontPorch + mode.vSync - 1));
        Write16(ft812::REG_HSIZE, mode.hVisible);
        Write16(ft812::REG_VSIZE, mode.vVisible);
        Write8(ft812::REG_SWIZZLE, 0);
        Write8(ft812::REG_PCLK_POL, 0);
        Write8(ft812::REG_CSPREAD, 0);
        WriteDisplayList({ft812::CLEAR_COLOR_RGB(0, 0, 0), ft812::CLEAR(1, 1, 1), ft812::DISPLAY()});
        Write8(ft812::REG_DLSWAP, ft812::DLSWAP_FRAME);
        Write8(ft812::REG_PCLK, mode.pclkDivider);
        Write8(ft812::REG_INT_MASK, ft812::INT_SWAP);
        Write8(ft812::REG_INT_EN, 1);
    }

    // --- Picture output ---------------------------------------------------------------------

    // A frame buffer of the current mode's size; the library draws into it as the beam
    // passes each line.
    void EnableOutput(bool drawing = true)
    {
        EveTiming timing{};
        EveGetTiming(chip_, &timing);
        width_ = timing.hsize;
        height_ = timing.vsize;
        frame_.assign(static_cast<size_t>(width_) * height_, 0);
        EveSetOutput(chip_, frame_.data(), width_, width_, height_, drawing ? 1 : 0);
    }

    // Run the chip, event by event, until one more frame has been scanned out.
    void NextFrame()
    {
        const uint64_t frames = EveCompletedFrames(chip_);
        while (EveCompletedFrames(chip_) == frames)
            EveAdvance(chip_, EveClocksToNextEvent(chip_));
    }

    // Write a display list to RAM_DL, swap it in at the next frame end, then let one whole
    // frame be drawn with it.
    void ShowDisplayList(const std::vector<uint32_t>& words)
    {
        WriteDisplayList(words);
        Write8(ft812::REG_DLSWAP, ft812::DLSWAP_FRAME);
        NextFrame(); // the swap happens at the end of this frame
        NextFrame(); // a whole frame drawn with the new list
    }

    void WriteDisplayList(const std::vector<uint32_t>& words)
    {
        const std::vector<uint8_t> bytes = Bytes(words);
        Write(ft812::RAM_DL, bytes.data(), bytes.size());
    }

    uint32_t Width() const { return width_; }
    uint32_t Height() const { return height_; }
    const std::vector<uint32_t>& Frame() const { return frame_; }
    uint32_t Pixel(uint32_t x, uint32_t y) const { return frame_[static_cast<size_t>(y) * width_ + x] & kRgbMask; }

    // --- Coprocessor ------------------------------------------------------------------------

    // Feed commands through REG_CMDB_WRITE in pieces of at most REG_CMDB_SPACE bytes,
    // letting the chip run while the ring is full. Fails when the coprocessor faults.
    void CommandBytes(const std::vector<uint8_t>& bytes)
    {
        size_t pos = 0;
        while (pos < bytes.size())
        {
            const uint32_t space = Read16(ft812::REG_CMDB_SPACE);
            if ((space & (kWordBytes - 1)) != 0)
                Fail("coprocessor fault: " + FaultReason());
            if (space == 0)
            {
                EveAdvance(chip_, kPollClocks);
                continue;
            }
            const size_t n = std::min<size_t>(space, bytes.size() - pos);
            Write(ft812::REG_CMDB_WRITE, bytes.data() + pos, n);
            pos += n;
        }
    }
    void Command(const std::vector<uint32_t>& words) { CommandBytes(Bytes(words)); }

    // Run until the coprocessor has executed everything in the ring.
    void WaitIdle()
    {
        WaitFor(
            [&] {
                const uint32_t space = Read16(ft812::REG_CMDB_SPACE);
                if ((space & (kWordBytes - 1)) != 0)
                    Fail("coprocessor fault: " + FaultReason());
                return space == ft812::CMDB_SPACE_IDLE;
            },
            "the coprocessor never became idle");
    }

    // The ring offset of the next command: results of a command are read back from the
    // words it occupied, counted from here.
    uint32_t RingOffset() { return Read16(ft812::REG_CMD_WRITE); }
    uint32_t RingWord(uint32_t offset) { return Read32(ft812::RAM_CMD + (offset % ft812::RAM_CMD_SIZE)); }

    std::string FaultReason() const
    {
        EveCoproView view{};
        EveGetCoprocessor(chip_, &view);
        return view.faultReason;
    }

    // --- Helpers ----------------------------------------------------------------------------

    template <typename Done>
    void WaitFor(Done done, const char* what)
    {
        for (int i = 0; !done(); ++i)
        {
            if (i == kMaxPolls)
                Fail(what);
            EveAdvance(chip_, kPollClocks);
        }
    }

private:
    EveChip* chip_ = nullptr;
    std::vector<uint32_t> frame_;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
};

// Two 0xRRGGBB colors within `tolerance` steps on every channel.
inline bool Near(uint32_t a, uint32_t b, uint32_t tolerance)
{
    constexpr uint32_t kChannelShifts[] = {16, 8, 0};
    constexpr uint32_t kChannelMask = 0xFF;
    for (uint32_t shift : kChannelShifts)
    {
        const uint32_t x = (a >> shift) & kChannelMask, y = (b >> shift) & kChannelMask;
        if ((x > y ? x - y : y - x) > tolerance)
            return false;
    }
    return true;
}

// A command followed by a NUL-terminated string, padded to whole words.
inline std::vector<uint8_t> WithString(const std::vector<uint32_t>& words, const std::string& text)
{
    std::vector<uint8_t> bytes = Host::Bytes(words);
    bytes.insert(bytes.end(), text.begin(), text.end());
    bytes.push_back(0);
    while (bytes.size() % kWordBytes != 0)
        bytes.push_back(0);
    return bytes;
}

// A command followed by data bytes, padded to whole words.
inline std::vector<uint8_t> WithData(const std::vector<uint32_t>& words, const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> bytes = Host::Bytes(words);
    bytes.insert(bytes.end(), data.begin(), data.end());
    while (bytes.size() % kWordBytes != 0)
        bytes.push_back(0);
    return bytes;
}

// An environment variable, "" when it is not set.
inline std::string Environment(const char* name)
{
#ifdef _MSC_VER
    // MSVC deprecates getenv; _dupenv_s is its own replacement.
    char* value = nullptr;
    size_t size = 0;
    if (_dupenv_s(&value, &size, name) != 0 || value == nullptr)
        return {};
    std::string text(value);
    std::free(value);
    return text;
#else
    const char* value = std::getenv(name);
    return value != nullptr ? value : "";
#endif
}

// The FT81x ROM image: from the path given, else from $EVE_ROM_PATH, else the repository's
// rom/ft81x.rom (EVE_EXAMPLE_ROM, set by examples/CMakeLists.txt); empty when there is none.
inline std::vector<uint8_t> LoadRom(const char* path)
{
    std::string name = path != nullptr ? path : Environment("EVE_ROM_PATH");
#ifdef EVE_EXAMPLE_ROM
    if (name.empty())
    {
        name = EVE_EXAMPLE_ROM;
        if (!std::ifstream(name, std::ios::binary))
            return {};
    }
#endif
    if (name.empty())
        return {};
    std::ifstream file(name, std::ios::binary);
    if (!file)
        Host::Fail("cannot read the ROM image " + name);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

} // namespace example
