// unreal-eve - example 07: snapshots, rewind and dirty pages.
//
// A snapshot of the chip is the fixed-size control state (EveSaveState) plus the contents
// of its memory regions (EveGetRegion: RAM_G, both display lists, registers, the command
// ring, ...), which the host copies itself. The example
//   1. starts an animation and takes a snapshot in the middle of it, with commands still
//      waiting in the ring;
//   2. runs on and records a checksum of every frame;
//   3. restores the snapshot (regions first, EveMemoryRestored, then EveLoadState), runs
//      the same span again and gets the same frames;
//   4. shows the dirty page bits a host uses for incremental snapshots: after
//      EveClearDirty, only the pages written since are marked.
#include "ft812.h"
#include "host.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace ft812;

namespace
{

constexpr uint32_t kFull = 255;
constexpr uint32_t kBackgroundBlue = 64;
constexpr uint32_t kFramesBefore = 5, kFramesAfter = 10;
constexpr int32_t kSquare = 32, kStep = 7, kRows = 4; // the animation, in pixels
constexpr uint32_t kTouchedBytes = 10000;          // written into RAM_G for the dirty bits
constexpr uint32_t kTouchedAddress = 0x20000;
constexpr uint32_t kPageBytes = 4096;               // one dirty bit per 4 KB page
constexpr uint32_t kBitsPerWord = 64;

struct Snapshot
{
    std::vector<uint8_t> state;
    std::vector<std::vector<uint8_t>> regions;
};

Snapshot Save(EveChip* chip)
{
    Snapshot s;
    s.state.resize(EveStateSize(chip));
    EveSaveState(chip, s.state.data());
    for (size_t i = 0; i < EveRegionCount(chip); ++i)
    {
        EveRegion region{};
        EveGetRegion(chip, i, &region);
        s.regions.emplace_back(region.base, region.base + region.size);
    }
    return s;
}

bool Restore(EveChip* chip, const Snapshot& s)
{
    for (size_t i = 0; i < EveRegionCount(chip); ++i)
    {
        EveRegion region{};
        EveGetRegion(chip, i, &region);
        std::copy(s.regions[i].begin(), s.regions[i].end(), region.base);
    }
    EveMemoryRestored(chip);
    return EveLoadState(chip, s.state.data(), s.state.size()) == 0;
}

// FNV-1a over the frame buffer.
uint64_t Checksum(const std::vector<uint32_t>& frame)
{
    constexpr uint64_t kOffset = 1469598103934665603ULL, kPrime = 1099511628211ULL;
    uint64_t h = kOffset;
    for (uint32_t p : frame)
        h = (h ^ p) * kPrime;
    return h;
}

// One animation step through the coprocessor: a list with squares at `phase`.
void QueueFrame(example::Host& host, int32_t phase)
{
    std::vector<uint32_t> cmd = {CMD_DLSTART, CLEAR_COLOR_RGB(0, 0, kBackgroundBlue), CLEAR(1, 1, 1), BEGIN(RECTS)};
    for (int32_t row = 0; row < kRows; ++row)
    {
        const int32_t x = (phase * kStep * (row + 1)) % static_cast<int32_t>(host.Width() - kSquare);
        const int32_t y = kSquare * (2 * row + 1);
        cmd.insert(cmd.end(), {COLOR_RGB(kFull, static_cast<uint32_t>(row) * kFull / kRows, 0),
                               VERTEX2II(static_cast<uint32_t>(x), static_cast<uint32_t>(y)),
                               VERTEX2II(static_cast<uint32_t>(x + kSquare), static_cast<uint32_t>(y + kSquare))});
    }
    cmd.insert(cmd.end(), {END(), DISPLAY(), CMD_SWAP});
    host.Command(cmd);
}

std::vector<uint64_t> RunFrames(example::Host& host, int32_t firstPhase, uint32_t count)
{
    std::vector<uint64_t> sums;
    for (uint32_t i = 0; i < count; ++i)
    {
        host.NextFrame();
        sums.push_back(Checksum(host.Frame()));
        QueueFrame(host, firstPhase + static_cast<int32_t>(i) + 1);
    }
    return sums;
}

size_t DirtyPages(EveChip* chip, const char* name)
{
    for (size_t i = 0; i < EveRegionCount(chip); ++i)
    {
        EveRegion region{};
        EveGetRegion(chip, i, &region);
        if (std::string(region.name) != name)
            continue;
        size_t count = 0;
        for (size_t page = 0; page < region.pageCount; ++page)
            count += (region.dirty[page / kBitsPerWord] >> (page % kBitsPerWord)) & 1;
        return count;
    }
    return 0;
}

} // namespace

int main()
{
    example::Host host;
    host.Boot();
    host.EnableOutput();

    std::printf("state %zu bytes; regions:", EveStateSize(host.chip()));
    for (size_t i = 0; i < EveRegionCount(host.chip()); ++i)
    {
        EveRegion region{};
        EveGetRegion(host.chip(), i, &region);
        std::printf(" %s %zu", region.name, region.size);
    }
    std::printf("\n");

    QueueFrame(host, 0);
    RunFrames(host, 0, kFramesBefore);
    // Mid-animation: the next frame's commands are in the ring, a swap is pending.
    const Snapshot snapshot = Save(host.chip());
    const uint64_t clocksAtSnapshot = EveTotalClocks(host.chip());
    const std::vector<uint64_t> first = RunFrames(host, kFramesBefore, kFramesAfter);

    if (!Restore(host.chip(), snapshot))
        example::Host::Fail(std::string("EveLoadState: ") + EveLastError());
    std::printf("restored to clock %llu (was %llu)\n", static_cast<unsigned long long>(EveTotalClocks(host.chip())),
                static_cast<unsigned long long>(clocksAtSnapshot));
    const std::vector<uint64_t> second = RunFrames(host, kFramesBefore, kFramesAfter);

    bool ok = EveTotalClocks(host.chip()) != 0;
    for (uint32_t i = 0; i < kFramesAfter; ++i)
    {
        std::printf("frame %2u: %016llX %016llX %s\n", i, static_cast<unsigned long long>(first[i]),
                    static_cast<unsigned long long>(second[i]), first[i] == second[i] ? "same" : "DIFFERENT");
        ok &= first[i] == second[i];
    }

    // Dirty pages: clear, write into RAM_G, count.
    EveClearDirty(host.chip());
    const std::vector<uint8_t> data(kTouchedBytes, static_cast<uint8_t>(kFull));
    host.Write(kTouchedAddress, data.data(), data.size());
    const size_t dirty = DirtyPages(host.chip(), "RAM_G");
    const size_t expected = (kTouchedAddress + kTouchedBytes - 1) / kPageBytes - kTouchedAddress / kPageBytes + 1;
    std::printf("RAM_G pages dirty after writing %u bytes: %zu (expected %zu)\n", kTouchedBytes, dirty, expected);
    ok &= dirty == expected;

    std::printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
