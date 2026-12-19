// unreal-eve - CMD_CALIBRATE: the touch transform from three taps, as the FT81x firmware works it out.
//
// The command appends a list of two-colour dots to the one being built (the dot's place and
// size come from REG_MACRO_0 and REG_MACRO_1), shows it and waits for the swap. Then for
// each target - 10, 90, 50 percent across the screen and 10, 50, 90 percent down (across and
// down swap with a portrait REG_ROTATE) - it puts the dot there and waits for a tap:
//  - untouched (REG_TOUCH_RAW_XY all ones) the dot pulses, its size the negated REG_CLOCK in
//    units of 100000 clocks, low 8 bits;
//  - touched, the dot grows (256) and the firmware keeps a reading: on a resistive panel the
//    one at the lowest REG_TOUCH_RZ (the latest of equal ones), on a capacitive one the last
//    before the release;
//  - released (REG_TOUCH_RAW_XY negative), a tap shorter than 4 frames is ignored; else it
//    plays a click (REG_SOUND 0x14, REG_PLAY) and takes the reading, X the high half.
// The firmware keeps the readings and the targets in its RAM (X at 0x30916C, Y at 0x309178,
// the targets at 0x309184 and 0x309190) and solves the transform by Cramer's rule in 32-bit
// arithmetic with its muldiv(n, 65536, det); for C and F it first halves the determinant and
// the X readings until the determinant is within 0x100000. The result is all ones, 0 when the
// determinant is 0 (observed). CMD_TOUCH_TRANSFORM solves the same way for the readings and
// targets given (x0, y0 ... x2, y2, then the targets), its result after them.
#include "eve-copro.h"
#include "eve-render.h"

namespace EveLib
{

namespace
{

constexpr uint32_t kDlswapFrame = 2;
constexpr uint32_t kVertexFormatQuarters = 2;      // VERTEX_FORMAT(2): quarter pixels
constexpr uint32_t kQuarters = 4;
constexpr uint32_t kOuterSize = 0x120, kCentreSize = 0x10, kTouchedSize = 0x100; // POINT_SIZE, 1/16 pixel
constexpr uint32_t kWhite = 0xFFFFFF, kColorMask = 0xFFFFFF;
constexpr uint32_t kMacroPlace = 0, kMacroSize = 1;
constexpr uint32_t kPointSizeMask = 0x1FFF, kVertexFieldMask = 0x7FFF, kVertexXShift = 15;
constexpr uint32_t kVertex2fOpcode = 1u << 30;
constexpr uint32_t kPulseClocks = 100000;          // the pulse's REG_CLOCK unit
constexpr uint32_t kPulseMask = 0xFF;
constexpr uint32_t kTargets = 3;
constexpr uint32_t kPercent = 100;
constexpr uint32_t kTargetAcross[kTargets] = {10, 90, 50}, kTargetDown[kTargets] = {10, 50, 90};
constexpr uint32_t kPortraitBit = 2;
constexpr uint32_t kNoTouch = 0xFFFFFFFF;
constexpr uint32_t kCapacitiveBit = 15;            // REG_TOUCH_CONFIG bit 15 clear: capacitive
constexpr uint32_t kHalfShift = 16, kHalfMask = 0xFFFF;
constexpr int32_t kShortestTap = 4;                // frames
constexpr uint32_t kClickSound = 0x14;
constexpr uint32_t kPlay = 0xFFFFFFFF;
constexpr int32_t kFixedOne = 0x10000;
constexpr int32_t kDetLimit = 0x100000;
constexpr uint32_t kSuccess = 0xFFFFFFFF, kFailure = 0;

// The firmware's RAM (offsets in the 0x309000 region)
constexpr uint32_t kReadingAt = 0x168;             // the reading kept while touched
constexpr uint32_t kRawXAt = 0x16C, kRawYAt = 0x178, kTargetXAt = 0x184, kTargetYAt = 0x190;

// The command's stages (CoproState::stage); `done` counts the taps taken, `total` keeps the
// lowest pressure seen, `crc` the frame of the touch; the reading is in the firmware's RAM.
enum : uint8_t
{
    kStageSwap,    // the list shown when REG_DLSWAP is 0
    kStageWait,    // the dot pulses until a touch
    kStageHeld,    // touched: the reading followed until the release
    kStageSolve,   // the three taps taken
};

uint32_t Dl(uint32_t opcode, uint32_t fields)
{
    return (opcode << kOpcodeShift) | fields;
}

uint32_t Special(const EveChip& chip, uint32_t offset)
{
    const uint8_t* p = chip.regions[RegionSpecial].base + offset;
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

void SetSpecial(EveChip& chip, uint32_t offset, uint32_t value)
{
    Region& special = chip.regions[RegionSpecial];
    uint8_t* p = special.base + offset;
    for (uint32_t i = 0; i < kRingWordBytes; ++i)
        p[i] = static_cast<uint8_t>(value >> (8 * i));
    special.MarkDirtyRange(offset, kRingWordBytes);
}

uint32_t Target(const EveChip& chip, bool across, uint32_t percent)
{
    const bool portrait = (RegGet(chip, Reg::Rotate) & kPortraitBit) != 0;
    const uint32_t size = RegGet(chip, across != portrait ? Reg::Hsize : Reg::Vsize);
    return static_cast<uint32_t>(FirmwareMulDivRun(static_cast<int32_t>(size), static_cast<int32_t>(percent),
                                                   static_cast<int32_t>(kPercent))
                                     .value);
}

void PlaceDot(EveChip& chip, uint32_t index)
{
    const uint32_t x = Special(chip, kTargetXAt + kRingWordBytes * index) * kQuarters;
    const uint32_t y = Special(chip, kTargetYAt + kRingWordBytes * index) * kQuarters;
    WriteRegister32(chip, Reg::Macro0,
                    kVertex2fOpcode | (x & kVertexFieldMask) << kVertexXShift | (y & kVertexFieldMask));
}

void PointSizeMacro(EveChip& chip, uint32_t size)
{
    WriteRegister32(chip, Reg::Macro1, Dl(kOpPointSize, size & kPointSizeMask));
}

void Pulse(EveChip& chip)
{
    const int32_t clock = static_cast<int32_t>(RegReadValue(chip, RegisterInfo(chip, Reg::Clock)));
    PointSizeMacro(chip, (0u - static_cast<uint32_t>(clock / static_cast<int32_t>(kPulseClocks))) & kPulseMask);
}

bool Released(uint32_t raw)
{
    return static_cast<int32_t>(raw) < 0;
}

// Follows the taps as far as the registers let it; true when the three are taken
bool Follow(EveChip& chip)
{
    CoproState& c = chip.state.copro;
    const bool capacitive = ((RegGet(chip, Reg::TouchConfig) >> kCapacitiveBit) & 1) == 0;
    for (;;)
    {
        const uint32_t raw = RegGet(chip, Reg::TouchRawXy);
        if (c.stage == kStageWait)
        {
            if (raw == kNoTouch)
            {
                Pulse(chip);
                return false;
            }
            PointSizeMacro(chip, kTouchedSize);
            c.crc = RegGet(chip, Reg::Frames);
            c.total = RegGet(chip, Reg::TouchRz);
            SetSpecial(chip, kReadingAt, raw);
            c.stage = kStageHeld;
        }
        if (capacitive)
        {
            // The reading before the release
            if (!(Released(raw) && !Released(Special(chip, kReadingAt))))
            {
                SetSpecial(chip, kReadingAt, raw);
                return false;
            }
        }
        else
        {
            const uint32_t rz = RegGet(chip, Reg::TouchRz);
            if (static_cast<int32_t>(rz) <= static_cast<int32_t>(c.total))
            {
                c.total = rz;
                if (!Released(raw))
                    SetSpecial(chip, kReadingAt, raw);
            }
            if (!Released(raw))
                return false;
        }
        c.stage = kStageWait;
        if (static_cast<int32_t>(RegGet(chip, Reg::Frames) - c.crc) < kShortestTap)
        {
            // Too short: the dot pulses again (a reading all ones but negative is a touch
            // released at once, for ever)
            if (Released(raw) && raw != kNoTouch)
                return false;
            continue;
        }
        WriteRegister32(chip, Reg::Sound, kClickSound);
        WriteRegister32(chip, Reg::Play, kPlay);
        const uint32_t reading = Special(chip, kReadingAt);
        SetSpecial(chip, kRawXAt + kRingWordBytes * c.done, reading >> kHalfShift);
        SetSpecial(chip, kRawYAt + kRingWordBytes * c.done, reading & kHalfMask);
        if (++c.done == kTargets)
        {
            c.stage = kStageSolve;
            return true;
        }
        PlaceDot(chip, c.done);
    }
}

int32_t At(const EveChip& chip, uint32_t offset, uint32_t index)
{
    return static_cast<int32_t>(Special(chip, offset + kRingWordBytes * index));
}

uint32_t Wrap(int64_t v)
{
    return static_cast<uint32_t>(v);
}

// sum over i of t[i] * (u[i + 1] - u[i + 2]), in 32 bits
int32_t Cross(const int32_t t[kTargets], const int32_t u[kTargets])
{
    uint32_t sum = 0;
    for (uint32_t i = 0; i < kTargets; ++i)
        sum += Wrap(t[i]) * (Wrap(u[(i + 1) % kTargets]) - Wrap(u[(i + 2) % kTargets]));
    return static_cast<int32_t>(sum);
}

// The transform from the readings, written to REG_TOUCH_TRANSFORM_A ... F; the result
uint32_t Solve(EveChip& chip)
{
    int32_t x[kTargets], y[kTargets], tx[kTargets], ty[kTargets];
    for (uint32_t i = 0; i < kTargets; ++i)
    {
        x[i] = At(chip, kRawXAt, i);
        y[i] = At(chip, kRawYAt, i);
        tx[i] = At(chip, kTargetXAt, i);
        ty[i] = At(chip, kTargetYAt, i);
    }
    // The firmware's signs: det = sum x[i] (y[i + 2] - y[i + 1])
    const int32_t det = static_cast<int32_t>(0u - Wrap(Cross(x, y)));
    const auto coefficient = [&](int32_t numerator, int32_t divisor) {
        return static_cast<uint32_t>(FirmwareMulDivRun(numerator, kFixedOne, divisor).value);
    };
    const Reg rows[2][3] = {{Reg::TouchTransformA, Reg::TouchTransformB, Reg::TouchTransformC},
                            {Reg::TouchTransformD, Reg::TouchTransformE, Reg::TouchTransformF}};
    const int32_t* targets[2] = {tx, ty};
    for (uint32_t row = 0; row < 2; ++row)
    {
        WriteRegister32(chip, rows[row][0], coefficient(static_cast<int32_t>(0u - Wrap(Cross(targets[row], y))), det));
        WriteRegister32(chip, rows[row][1], coefficient(Cross(targets[row], x), det));
    }
    int32_t d = det;
    while (d > kDetLimit || d < -kDetLimit)
    {
        d >>= 1;
        for (uint32_t i = 0; i < kTargets; ++i)
        {
            x[i] >>= 1;
            SetSpecial(chip, kRawXAt + kRingWordBytes * i, static_cast<uint32_t>(x[i]));
        }
    }
    for (uint32_t row = 0; row < 2; ++row)
    {
        // sum t[i] (x[i + 1] y[i + 2] - x[i + 2] y[i + 1]), negated
        uint32_t sum = 0;
        const int32_t* t = targets[row];
        for (uint32_t i = 0; i < kTargets; ++i)
        {
            const uint32_t j = (i + 1) % kTargets, k = (i + 2) % kTargets;
            sum += Wrap(t[i]) * (Wrap(x[j]) * Wrap(y[k]) - Wrap(x[k]) * Wrap(y[j]));
        }
        WriteRegister32(chip, rows[row][2], coefficient(static_cast<int32_t>(0u - sum), d));
    }
    return det != 0 ? kSuccess : kFailure;
}

} // namespace

bool CalibrateBegin(EveChip& chip)
{
    CoproState& c = chip.state.copro;
    const uint32_t words[] = {Dl(kOpVertexFormat, kVertexFormatQuarters),
                              Dl(kOpBegin, kPrimPoints),
                              Dl(kOpColorRgb, c.bgColor & kColorMask),
                              Dl(kOpPointSize, kOuterSize),
                              Dl(kOpMacro, kMacroPlace),
                              Dl(kOpColorRgb, c.fgColor & kColorMask),
                              Dl(kOpMacro, kMacroSize),
                              Dl(kOpMacro, kMacroPlace),
                              Dl(kOpColorRgb, kWhite),
                              Dl(kOpPointSize, kCentreSize),
                              Dl(kOpMacro, kMacroPlace),
                              Dl(kOpDisplay, 0)};
    for (uint32_t word : words)
        if (!WriteDlWord(chip, word))
            return false;
    WriteRegister32(chip, Reg::Dlswap, kDlswapFrame);
    for (uint32_t i = 0; i < kTargets; ++i)
    {
        SetSpecial(chip, kTargetXAt + kRingWordBytes * i, Target(chip, true, kTargetAcross[i]));
        SetSpecial(chip, kTargetYAt + kRingWordBytes * i, Target(chip, false, kTargetDown[i]));
    }
    c.stage = kStageSwap;
    c.done = 0;
    return false;
}

StepPlan CalibratePlan(EveChip& chip)
{
    CoproState& c = chip.state.copro;
    if (c.stage == kStageSwap)
    {
        if (RegGet(chip, Reg::Dlswap) != 0)
        {
            c.phase = EVE_COPRO_WAITING_SWAP;
            return NotReady();
        }
        c.stage = kStageWait;
        PlaceDot(chip, 0);
    }
    if (c.stage != kStageSolve && !Follow(chip))
    {
        c.phase = EVE_COPRO_EXECUTING;
        return NotReady();
    }
    return StepPlan{true, 0, 0};
}

void TouchTransformCommand(EveChip& chip)
{
    constexpr uint32_t kResultParam = 4 * kTargets;
    const CoproState& c = chip.state.copro;
    for (uint32_t i = 0; i < kTargets; ++i)
    {
        SetSpecial(chip, kRawXAt + kRingWordBytes * i, c.params[2 * i]);
        SetSpecial(chip, kRawYAt + kRingWordBytes * i, c.params[2 * i + 1]);
        SetSpecial(chip, kTargetXAt + kRingWordBytes * i, c.params[2 * kTargets + 2 * i]);
        SetSpecial(chip, kTargetYAt + kRingWordBytes * i, c.params[2 * kTargets + 2 * i + 1]);
    }
    WriteRingResult(chip, kResultParam, Solve(chip));
}

void CalibrateApply(EveChip& chip)
{
    WriteRingResult(chip, 0, Solve(chip));
    CompleteCommand(chip);
}

bool CalibrateWaiting(const EveChip& chip)
{
    const CoproState& c = chip.state.copro;
    return c.command == kCmdCalibrate && c.phase == EVE_COPRO_EXECUTING;
}

} // namespace EveLib
