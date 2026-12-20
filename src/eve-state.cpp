// unreal-eve - stable snapshot and in-flight operation records, regions API.
#include "eve-internal.h"

namespace EveLib
{

namespace
{

bool ValidState(const ControlState& state, const EveChip& chip)
{
    if (state.magic != kStateMagic)
    {
        SetLastError("EveLoadState: not an eve-emu state");
        return false;
    }
    const bool current = state.version == kStateVersion && state.size == sizeof(ControlState);
    const bool withoutAnimation = state.version == kStateVersionWithoutAnimation && state.size == kStateSizeWithoutAnimation;
    const bool withoutSketch = state.version == kStateVersionWithoutSketch && state.size == kStateSizeWithoutSketch;
    const bool withoutTiming = state.version == kStateVersionWithoutTiming && state.size == kStateSizeWithoutTiming;
    const bool withoutFifoTiming =
        state.version == kStateVersionWithoutFifoTiming && state.size == kStateSizeWithoutFifoTiming;
    const bool oldVideo = state.version == kStateVersionOldVideo && state.size == kStateSizeWithoutTouch;
    const bool withoutTouch = state.version == kStateVersionWithoutTouch && state.size == kStateSizeWithoutTouch;
    const bool withoutSound = state.version == kStateVersionWithoutSound && state.size == kStateSizeWithoutSound;
    const bool withoutCalibrateClock =
        state.version == kStateVersionWithoutCalibrateClock && state.size == kStateSizeWithoutCalibrateClock;
    if (!current && !oldVideo && !withoutAnimation && !withoutSketch && !withoutTiming && !withoutFifoTiming &&
        !withoutTouch && !withoutSound && !withoutCalibrateClock)
    {
        SetLastError("EveLoadState: state version or size does not match this library");
        return false;
    }
    if (state.model != static_cast<uint32_t>(chip.table->model))
    {
        SetLastError("EveLoadState: state belongs to another chip model");
        return false;
    }
    return true;
}

} // namespace

void StateLoaded(EveChip& chip)
{
    DrawingInvalidate(chip);
    CoproStateLoaded(chip);
}

void MemoryRestored(EveChip& chip)
{
    DrawingInvalidate(chip);
}

} // namespace EveLib

using namespace EveLib;

extern "C" {

size_t EveStateSize(const EveChip* chip)
{
    (void)chip;
    return sizeof(ControlState);
}

void EveSaveState(const EveChip* chip, void* out)
{
    std::memcpy(out, &chip->state, sizeof(ControlState));
}

int EveLoadState(EveChip* chip, const void* in, size_t size)
{
    SetLastError("");
    // Older records are this one without the trailing parts: version 8 without the
    // AnimationState and what follows it (no animation), 9 without the SketchState, 10
    // without the CoproTimingState (REG_CMD_READ is the coprocessor's position), 11 without
    // the FifoTimingState (REG_MEDIAFIFO_READ is), 12 and 13 without the TouchState (the
    // trackers' cost is taken again at the next poll), 14 without the SoundState (the sound
    // engine starts idle), 15 without the CalibrateClockState (a CMD_CALIBRATE in flight
    // follows the touch as without firmware timing). Before 13 the VideoState was another.
    if (in == nullptr || (size != sizeof(ControlState) && size != kStateSizeWithoutAnimation &&
                          size != kStateSizeWithoutSketch && size != kStateSizeWithoutTiming &&
                          size != kStateSizeWithoutFifoTiming && size != kStateSizeWithoutTouch &&
                          size != kStateSizeWithoutSound && size != kStateSizeWithoutCalibrateClock))
    {
        SetLastError("EveLoadState: wrong state size");
        return 1;
    }
    ControlState state{};
    state.sketch.lastPosition = kSketchNoPosition;
    std::memcpy(&state, in, size);
    if (!ValidState(state, *chip))
        return 1;
    if (state.version < kStateVersionWithoutTouch)
        state.copro.video = VideoState{}; // a video in flight is not carried over
    const bool withoutSound = state.version < kStateVersionWithoutCalibrateClock;
    if (state.version < kStateVersion)
        state.touch.sampled = state.touch.touched; // before 16 every touch was taken
    state.version = kStateVersion;
    state.size = sizeof(ControlState);
    chip->state = state;
    StateLoaded(*chip);
    AudioStateLoaded(*chip, withoutSound);
    return 0;
}

size_t EveRegionCount(const EveChip* chip)
{
    (void)chip;
    return RegionCount;
}

void EveGetRegion(const EveChip* chip, size_t index, EveRegion* out)
{
    if (index >= RegionCount)
    {
        *out = EveRegion{};
        return;
    }
    const Region& region = chip->regions[index];
    out->name = region.name;
    out->base = region.base;
    out->size = region.size;
    out->dirty = region.dirty;
    out->pageCount = region.pageCount;
}

void EveClearDirty(EveChip* chip)
{
    for (Region& region : chip->regions)
        std::memset(region.dirty, 0, ((region.pageCount + kPagesPerWord - 1) / kPagesPerWord) * sizeof(uint64_t));
}

void EveMemoryRestored(EveChip* chip)
{
    MemoryRestored(*chip);
}

} // extern "C"
