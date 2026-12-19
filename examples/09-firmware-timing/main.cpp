// unreal-eve - example 09: coprocessor time.
//
// By default every coprocessor command completes as soon as it is in the ring. With
// EveSetCoprocessorTiming(EVE_COPRO_TIMING_FIRMWARE) each one takes the system clocks the
// chip's firmware spends on it, and REG_CMD_READ moves when it is done. Shown here:
//   - how long a few commands take, timed and instant;
//   - a command whose parameter comes later: it goes on when the parameter arrives.
// Prints a table; draws nothing.
#include "ft812.h"
#include "host.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace ft812;

namespace
{

constexpr uint64_t kSettleClocks = 100000;  // the coprocessor idle for a while before a command
constexpr uint64_t kPieceGapClocks = 10000; // the host comes back with a parameter this late
constexpr uint64_t kClocksPerMicrosecond = 1000000;
constexpr uint32_t kBackground = 0x204060;
constexpr uint32_t kFillBytes = 4096;
constexpr uint8_t kFillValue = 0x55;
constexpr uint32_t kRotation = 0x2000; // a twelfth of a turn, in 1/65536 turns
// Widgets and text (the text and the button need the ROM image's font).
constexpr int32_t kX = 40, kY = 40, kWidth = 200, kHeight = 30;
constexpr uint32_t kFont = 28;
constexpr uint32_t kProgressValue = 30, kProgressRange = 100;

uint32_t Pair(int32_t high, int32_t low)
{
    return (static_cast<uint32_t>(high) << 16) | (static_cast<uint32_t>(low) & 0xFFFF);
}

bool RingEmpty(example::Host& host)
{
    return host.Read16(REG_CMD_READ) == host.Read16(REG_CMD_WRITE);
}

// Run the chip, event by event, until the coprocessor has caught up with the ring; the
// system clocks that took.
uint64_t ClocksUntilDone(example::Host& host)
{
    const uint64_t start = EveTotalClocks(host.chip());
    for (int i = 0; !RingEmpty(host); ++i)
    {
        if (i == example::kMaxPolls)
            example::Host::Fail("the coprocessor never caught up");
        EveAdvance(host.chip(), EveClocksToNextEvent(host.chip())); // its next step, or a frame
    }
    return EveTotalClocks(host.chip()) - start;
}

// The clocks one command takes, from the host's write to REG_CMD_READ reaching it.
uint64_t Time(example::Host& host, const std::vector<uint8_t>& command)
{
    EveAdvance(host.chip(), kSettleClocks);
    host.CommandBytes(command);
    return ClocksUntilDone(host);
}

} // namespace

int main()
{
    const std::vector<uint8_t> rom = example::LoadRom(nullptr);
    const bool haveRom = !rom.empty();
    std::printf("ROM image: %s\n", haveRom ? "loaded" : "none (no text or button)");

    struct Row
    {
        const char* name;
        std::vector<uint8_t> command;
        bool needsRom;
    };
    const std::vector<Row> rows = {
        {"CMD_DLSTART", example::Host::Bytes({CMD_DLSTART}), false},
        {"CMD_BGCOLOR", example::Host::Bytes({CMD_BGCOLOR, kBackground}), false},
        {"CMD_MEMSET 4 KB", example::Host::Bytes({CMD_MEMSET, RAM_G, kFillValue, kFillBytes}), false},
        {"CMD_ROTATE", example::Host::Bytes({CMD_ROTATE, kRotation}), false},
        {"CMD_PROGRESS", example::Host::Bytes({CMD_PROGRESS, Pair(kY, kX), Pair(kHeight, kWidth), kProgressValue << 16, kProgressRange}), false},
        {"CMD_TEXT \"Hello\"", example::WithString({CMD_TEXT, Pair(kY, kX), kFont}, "Hello"), true},
        {"CMD_BUTTON \"OK\"", example::WithString({CMD_BUTTON, Pair(kY, kX), Pair(kHeight, kWidth), kFont}, "OK"), true},
    };

    example::Host timed(&rom);
    timed.Boot();
    EveSetCoprocessorTiming(timed.chip(), EVE_COPRO_TIMING_FIRMWARE);
    example::Host instant(&rom);
    instant.Boot();

    const uint64_t clocksPerMicrosecond = EveSystemClockHz(timed.chip()) / kClocksPerMicrosecond;
    std::printf("%-20s %10s %8s %8s\n", "command", "clocks", "us", "instant");
    bool ok = true;
    for (const Row& row : rows)
    {
        if (row.needsRom && !haveRom)
            continue;
        const uint64_t clocks = Time(timed, row.command);
        const uint64_t none = Time(instant, row.command);
        std::printf("%-20s %10llu %8.1f %8llu\n", row.name, static_cast<unsigned long long>(clocks),
                    static_cast<double>(clocks) / static_cast<double>(clocksPerMicrosecond),
                    static_cast<unsigned long long>(none));
        ok = ok && clocks > 0 && none == 0;
    }

    // A command in two pieces: CMD_BGCOLOR's code, then its color later. The firmware does
    // the work before the parameter, waits, and finishes a little after the color comes.
    EveAdvance(timed.chip(), kSettleClocks);
    timed.Command({CMD_BGCOLOR});
    EveAdvance(timed.chip(), kPieceGapClocks);
    const bool waited = !RingEmpty(timed);
    timed.Command({kBackground});
    const uint64_t after = ClocksUntilDone(timed);
    std::printf("CMD_BGCOLOR in two pieces: done %llu clocks after its color came\n",
                static_cast<unsigned long long>(after));
    ok = ok && waited && after > 0 && after < kPieceGapClocks;

    std::printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
