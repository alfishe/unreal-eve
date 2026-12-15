// unreal-eve - example 06: the chip inside an emulator's main loop.
//
// A host CPU (here a 3.5 MHz Z80-like machine, 50 host frames per second) runs a program
// that waits for the chip's interrupt (INT_N, raised at every display list swap), clears
// it by reading REG_INT_FLAGS and sends the next picture of a moving square. The emulator
// keeps the chip in step with the CPU:
//   - CPU time converts to chip system clocks exactly (an integer ratio with a remainder,
//     no drift);
//   - before every bus access the chip is caught up to the CPU's time;
//   - while the CPU waits, it skips ahead to the chip's next event
//     (EveClocksToNextEvent) instead of polling clock by clock.
// The same second of emulated time runs twice: drawing into the frame buffer and with
// drawing off (timing only, for a host that is not showing the picture), with identical
// timing. Writes host_loop.bmp.
#include "bmp.h"
#include "ft812.h"
#include "host.h"

#include <chrono>
#include <cstdio>
#include <vector>

using namespace ft812;

namespace
{

constexpr uint64_t kCpuHz = 3500000;    // host CPU clock (T-states per second)
constexpr uint64_t kHostFrameHz = 50;   // the host machine's own frame rate
constexpr uint64_t kSeconds = 1;        // emulated time per run
constexpr uint64_t kBusAccessTicks = 40; // CPU ticks the program spends per SPI transaction
constexpr uint32_t kFull = 255;
constexpr int32_t kSquare = 40, kStep = 6, kSquareY = 200; // pixels
constexpr uint64_t kMicrosecondsPerSecond = 1000000;

// CPU ticks -> chip system clocks, exactly: chip = cpu x chipHz / cpuHz, the remainder
// carried to the next call.
class ClockBridge
{
public:
    ClockBridge(uint64_t cpuHz, uint64_t chipHz) : cpuHz_(cpuHz), chipHz_(chipHz) {}
    uint64_t ToChip(uint64_t cpuTicks)
    {
        const uint64_t scaled = cpuTicks * chipHz_ + remainder_;
        remainder_ = scaled % cpuHz_;
        return scaled / cpuHz_;
    }
    // CPU ticks that cover at least `chipClocks` (rounded up).
    uint64_t ToCpu(uint64_t chipClocks) const { return (chipClocks * cpuHz_ + chipHz_ - 1) / chipHz_; }

private:
    uint64_t cpuHz_, chipHz_, remainder_ = 0;
};

struct Result
{
    uint64_t interrupts = 0;
    uint64_t frames = 0;
    uint32_t regFrames = 0;
    uint64_t expectedFrames = 0; // from the mode's frame period
    double hostSeconds = 0;
};

Result Run(bool drawing)
{
    example::Host host;
    host.Boot();
    host.EnableOutput(drawing);
    ClockBridge bridge(kCpuHz, EveSystemClockHz(host.chip()));
    EveTiming timing{};
    EveGetTiming(host.chip(), &timing);

    // The chip lags the CPU; Sync() brings it to the CPU's time before the bus is used.
    uint64_t cpuNow = 0, cpuSynced = 0;
    auto sync = [&] {
        EveAdvance(host.chip(), bridge.ToChip(cpuNow - cpuSynced));
        cpuSynced = cpuNow;
    };
    auto busAccess = [&] {
        sync();
        cpuNow += kBusAccessTicks;
    };

    Result r;
    int32_t x = 0;
    const auto start = std::chrono::steady_clock::now();
    const uint64_t ticksPerHostFrame = kCpuHz / kHostFrameHz;
    for (uint64_t hostFrame = 0; hostFrame < kSeconds * kHostFrameHz; ++hostFrame)
    {
        const uint64_t frameEnd = (hostFrame + 1) * ticksPerHostFrame;
        while (cpuNow < frameEnd)
        {
            sync();
            if (!EveIntAsserted(host.chip()))
            {
                // Waiting for INT_N: jump to the chip's next event or the host frame end.
                const uint64_t next = EveClocksToNextEvent(host.chip());
                const uint64_t ahead = next == UINT64_MAX ? frameEnd - cpuNow : bridge.ToCpu(next);
                cpuNow = std::min(frameEnd, cpuNow + std::max<uint64_t>(ahead, 1));
                continue;
            }
            // The interrupt: read (and so clear) REG_INT_FLAGS, send the next picture.
            busAccess();
            const uint8_t flags = host.Read8(REG_INT_FLAGS);
            if ((flags & INT_SWAP) == 0)
                continue;
            ++r.interrupts;
            x = (x + kStep) % static_cast<int32_t>(host.Width() - kSquare);
            busAccess();
            host.WriteDisplayList({CLEAR_COLOR_RGB(0, 0, 0), CLEAR(1, 1, 1), COLOR_RGB(kFull, kFull, 0), BEGIN(RECTS),
                                   VERTEX2II(static_cast<uint32_t>(x), kSquareY),
                                   VERTEX2II(static_cast<uint32_t>(x + kSquare), kSquareY + kSquare), END(), DISPLAY()});
            busAccess();
            host.Write8(REG_DLSWAP, DLSWAP_FRAME);
        }
        // Host frame end: an emulator would present its own screen here (and the chip's
        // picture from the frame buffer).
    }
    sync();
    r.hostSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    r.frames = EveCompletedFrames(host.chip());
    r.expectedFrames = EveSystemClockHz(host.chip()) * kSeconds / timing.framePeriodClocks;
    r.regFrames = host.Read32(REG_FRAMES);
    if (drawing)
        example::WriteBmp("host_loop.bmp", host.Frame(), host.Width(), host.Height());
    return r;
}

} // namespace

int main()
{
    const Result drawn = Run(true);
    const Result timed = Run(false);
    for (const Result* r : {&drawn, &timed})
        std::printf("%-12s frames %llu, REG_FRAMES %u, interrupts handled %llu, host time %.0f us\n",
                    r == &drawn ? "drawing:" : "timing only:", static_cast<unsigned long long>(r->frames), r->regFrames,
                    static_cast<unsigned long long>(r->interrupts), r->hostSeconds * kMicrosecondsPerSecond);

    // As many frames as the mode's frame period gives (a partial frame either way), one
    // swap interrupt per frame, the same with and without drawing.
    constexpr uint64_t kFrameSlack = 1;
    const bool ok = drawn.frames == timed.frames && drawn.interrupts == timed.interrupts &&
                    drawn.frames + kFrameSlack >= drawn.expectedFrames && drawn.frames <= drawn.expectedFrames + kFrameSlack &&
                    drawn.interrupts + kFrameSlack >= drawn.frames;
    std::printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
