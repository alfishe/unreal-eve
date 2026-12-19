// unreal-eve - the touch engine (resistive panel) and the host's touch.
//
// The host presses the panel at a pixel with a pressure (EveSetTouch) or lifts it
// (EveReleaseTouch). The panel is an ideal one: its reading (REG_TOUCH_RAW_XY) is the pixel,
// REG_TOUCH_RZ the pressure. REG_TOUCH_SCREEN_XY is the reading through
// REG_TOUCH_TRANSFORM_A ... F (32-bit sums, shifted down 16 bits). The engine samples at the
// host's touch and at every frame (a changed transform shows then). The scan looks the
// point's tag up when it draws its line: REG_TOUCH_TAG_XY takes the point, REG_TOUCH_TAG the
// tag (0x80008000 and 0 at each frame while not touched, the tag 0 for a point off the
// screen). Observed: REG_TOUCH_MODE and REG_TOUCH_RZTHRESH do not gate
// the touch, REG_TOUCH_DIRECT_XY and REG_TOUCH_DIRECT_Z1Z2 stay 0.
#include "eve-internal.h"

#include "eve-copro.h"
#include "eve-render.h"

namespace EveLib
{

namespace
{

constexpr uint32_t kNoRawXy = 0xFFFFFFFF;
constexpr uint32_t kNoRz = 0x7FFF;
constexpr uint32_t kNoScreenXy = 0x80008000;
constexpr uint32_t kHalfShift = 16;
constexpr uint32_t kHalfMask = 0xFFFF;

uint32_t Pack(int32_t x, int32_t y)
{
    return ((static_cast<uint32_t>(x) & kHalfMask) << kHalfShift) | (static_cast<uint32_t>(y) & kHalfMask);
}

// One coordinate through a row of the transform: a * x + b * y + c in 32 bits, >> 16
int32_t Through(const EveChip& chip, Reg a, Reg b, Reg c, int32_t x, int32_t y)
{
    const uint32_t sum = RegGet(chip, a) * static_cast<uint32_t>(x) + RegGet(chip, b) * static_cast<uint32_t>(y) +
                         RegGet(chip, c);
    return static_cast<int32_t>(sum) >> kHalfShift;
}

// Puts a value in a register; true when it changed
bool Put(EveChip& chip, Reg reg, uint32_t value)
{
    if (RegGet(chip, reg) == value)
        return false;
    RegSet(chip, reg, value);
    return true;
}

// The engine's reading: true when a register changed
bool Sample(EveChip& chip)
{
    const TouchState& t = chip.state.touch;
    bool changed = false;
    if (!t.touched)
    {
        changed |= Put(chip, Reg::TouchRawXy, kNoRawXy);
        changed |= Put(chip, Reg::TouchRz, kNoRz);
        changed |= Put(chip, Reg::TouchScreenXy, kNoScreenXy);
        return changed;
    }
    const int32_t x = static_cast<int16_t>(t.x), y = static_cast<int16_t>(t.y);
    const uint32_t screen = Pack(Through(chip, Reg::TouchTransformA, Reg::TouchTransformB, Reg::TouchTransformC, x, y),
                                 Through(chip, Reg::TouchTransformD, Reg::TouchTransformE, Reg::TouchTransformF, x, y));
    changed |= Put(chip, Reg::TouchRawXy, Pack(x, y));
    changed |= Put(chip, Reg::TouchRz, t.pressure);
    changed |= Put(chip, Reg::TouchScreenXy, screen);
    return changed;
}

} // namespace

void TouchFrame(EveChip& chip)
{
    if (!chip.state.touch.engine)
        return;
    bool changed = Sample(chip);
    changed |= chip.state.touch.tagChanged != 0;
    if (!chip.state.touch.touched)
    {
        changed |= Put(chip, Reg::TouchTagXy, kNoScreenXy);
        changed |= Put(chip, Reg::TouchTag, 0);
    }
    else if (!chip.state.touch.looked)
    {
        changed |= Put(chip, Reg::TouchTagXy, RegGet(chip, Reg::TouchScreenXy));
        changed |= Put(chip, Reg::TouchTag, 0);
    }
    chip.state.touch.looked = 0;
    chip.state.touch.tagChanged = 0;
    if (changed)
        TouchChanged(chip);
}

void TouchTagLooked(EveChip& chip, uint8_t tag)
{
    TouchState& t = chip.state.touch;
    const bool pointChanged = Put(chip, Reg::TouchTagXy, RegGet(chip, Reg::TouchScreenXy));
    const bool tagChanged = Put(chip, Reg::TouchTag, tag);
    if (pointChanged || tagChanged)
        t.tagChanged = 1;
    t.looked = 1;
}

bool TouchTagPoint(const EveChip& chip, uint32_t& line, uint32_t& column)
{
    if (!chip.state.touch.engine || !chip.state.touch.touched)
        return false;
    const uint32_t xy = RegGet(chip, Reg::TouchScreenXy);
    const int32_t x = static_cast<int16_t>(xy >> kHalfShift), y = static_cast<int16_t>(xy & kHalfMask);
    if (x < 0 || y < 0)
        return false;
    // Turned as REG_TAG_X / REG_TAG_Y are
    const bool swapped = kTagPointRotates && Portrait(chip);
    line = static_cast<uint32_t>(swapped ? x : y);
    column = static_cast<uint32_t>(swapped ? y : x);
    return true;
}

} // namespace EveLib

using namespace EveLib;

extern "C" {

void EveSetTouch(EveChip* chip, int32_t x, int32_t y, uint32_t pressure)
{
    TouchState& t = chip->state.touch;
    t.engine = 1;
    t.touched = 1;
    t.x = x;
    t.y = y;
    t.pressure = pressure & kHalfMask;
    if (Sample(*chip))
        TouchChanged(*chip);
}

void EveReleaseTouch(EveChip* chip)
{
    chip->state.touch.engine = 1;
    chip->state.touch.touched = 0;
    if (Sample(*chip))
        TouchChanged(*chip);
}

} // extern "C"
