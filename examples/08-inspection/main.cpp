// unreal-eve - example 08: looking inside the chip, for a debugger or a profiler.
//
// None of these calls changes the chip's state:
//   - EvePeek reads memory and registers without side effects (REG_INT_FLAGS stays set);
//   - EveGetDisplayList + EveDisassemble list the display list on screen;
//   - EveGetCoprocessor shows the ring pointers, the phase and the current matrix;
//   - EveGetFrameMetrics / EveGetLineCost report what each line cost against the clocks
//     the chip has for it, so a host can warn when a picture is too heavy to draw;
//   - EveProbePixel tells which display list command drew a pixel.
#include "ft812.h"
#include "host.h"

#include <cstdio>
#include <vector>

using namespace ft812;

namespace
{

constexpr uint32_t kFull = 255;
constexpr uint32_t kDisassemblyBytes = 96;
// A band of large overlapping blended discs: its lines cost more than the ones around it.
constexpr uint32_t kDiscs = 40, kDiscRadius = 60, kDiscSpacing = 12, kDiscY = 240;
constexpr uint32_t kDiscX0 = 80;
constexpr uint32_t kHalfAlpha = 128;
constexpr uint32_t kProbeX = 20, kProbeY = 20;   // on the background
constexpr uint32_t kBudgetMarginPercent = 20;    // warn above 80 % of a line's clocks

} // namespace

int main()
{
    example::Host host;
    host.Boot();
    host.EnableOutput();

    std::vector<uint32_t> dl = {CLEAR_COLOR_RGB(0, 0, kHalfAlpha), CLEAR(1, 1, 1), COLOR_A(kHalfAlpha),
                                POINT_SIZE(kDiscRadius * kSubpixels), BEGIN(POINTS)};
    for (uint32_t i = 0; i < kDiscs; ++i)
    {
        dl.push_back(COLOR_RGB(kFull, (i * kFull) / kDiscs, kFull - (i * kFull) / kDiscs));
        dl.push_back(VERTEX2F(static_cast<int32_t>((kDiscX0 + i * kDiscSpacing) * kSubpixels),
                              static_cast<int32_t>(kDiscY * kSubpixels)));
    }
    dl.insert(dl.end(), {END(), DISPLAY()});
    EveSetLineBudgetMargin(host.chip(), kBudgetMarginPercent);
    host.ShowDisplayList(dl);
    bool ok = true;

    // --- Registers without side effects ---------------------------------------------------
    // The swap raised INT_SWAP; a bus read would clear REG_INT_FLAGS, EvePeek does not.
    const uint8_t peeked = EvePeek(host.chip(), REG_INT_FLAGS);
    const uint8_t again = EvePeek(host.chip(), REG_INT_FLAGS);
    std::printf("REG_INT_FLAGS by EvePeek: %02X, again %02X; INT_N %s\n", peeked, again,
                EveIntAsserted(host.chip()) ? "low (asserted)" : "high");
    ok &= peeked == again && (peeked & INT_SWAP) != 0;

    // --- The display list on screen -------------------------------------------------------
    std::vector<uint32_t> words(RAM_DL_WORDS);
    const size_t count = EveGetDisplayList(host.chip(), 1, words.data(), words.size());
    // The whole list memory comes back (2048 words); a list ends at its DISPLAY.
    std::printf("display list on screen, the first words of %zu:\n", count);
    constexpr size_t kShown = 8;
    for (size_t i = 0; i < count && i < kShown; ++i)
    {
        char text[kDisassemblyBytes];
        EveDisassemble(words[i], text, sizeof(text));
        std::printf("  %4zu  %08X  %s\n", i, words[i], text);
    }
    ok &= count == RAM_DL_WORDS && words[dl.size() - 1] == DISPLAY();

    // --- The coprocessor -------------------------------------------------------------------
    EveCoproView copro{};
    EveGetCoprocessor(host.chip(), &copro);
    std::printf("coprocessor: phase %d, REG_CMD_READ %u, REG_CMD_WRITE %u, matrix a %d e %d (16.16)\n",
                static_cast<int>(copro.phase), copro.readPtr, copro.writePtr, copro.matrix[0], copro.matrix[4]);
    ok &= copro.phase == EVE_COPRO_IDLE;

    // --- Line costs of the last frame ------------------------------------------------------
    std::vector<uint16_t> lineClocks(host.Height());
    EveFrameMetrics metrics{};
    const size_t lines = EveGetFrameMetrics(host.chip(), &metrics, lineClocks.data(), lineClocks.size());
    std::printf("frame %llu: %u lines measured (%s), budget %u clocks per line (warning above %u)\n",
                static_cast<unsigned long long>(metrics.frame), static_cast<unsigned>(lines),
                metrics.valid != 0 ? "all drawn" : "not drawn", metrics.hardBudget, metrics.softBudget);
    std::printf("  worst line %u: %u clocks; lines over the warning %u, over the budget %u\n", metrics.worstLine,
                metrics.worstClocks, metrics.linesOverSoft, metrics.linesOverHard);
    EveLineCost cost{};
    EveGetLineCost(host.chip(), kDiscY, &cost);
    std::printf("  line %u: %u commands, %u fill clocks, %u total of %u%s\n", cost.line, cost.commands,
                cost.fillClocks, cost.totalClocks, cost.budget, cost.overflow != 0 ? " - OVERFLOW" : "");
    EveGetLineCost(host.chip(), kProbeY, &cost);
    std::printf("  line %u: %u commands, %u fill clocks, %u total of %u\n", cost.line, cost.commands, cost.fillClocks,
                cost.totalClocks, cost.budget);
    ok &= metrics.valid != 0 && metrics.worstLine + kDiscRadius >= kDiscY && metrics.worstLine <= kDiscY + kDiscRadius;

    // --- Who drew this pixel ---------------------------------------------------------------
    for (uint32_t x : {kProbeX, kDiscX0})
    {
        EvePixelSource source{};
        if (EveProbePixel(host.chip(), x, x == kProbeX ? kProbeY : kDiscY, &source) == 0 || source.written == 0)
            continue;
        char text[kDisassemblyBytes];
        EveDisassemble(source.command, text, sizeof(text));
        std::printf("pixel (%u, %u): %06X, last written by command %u: %s\n", x, x == kProbeX ? kProbeY : kDiscY,
                    source.color & example::kRgbMask, source.commandIndex, text);
    }

    std::printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
