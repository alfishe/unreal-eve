# Using unreal-eve

This page shows how to put the library into a host: the build, the chip's configuration, the bus, time, the picture, interrupts, decoders, the ROM image, snapshots and the inspection calls. [architecture.md](architecture.md) explains how it works inside; [examples.md](examples.md) walks through the example programs; the API itself is commented in [`include/eve/eve.h`](../include/eve/eve.h) and [`include/eve/decoders.h`](../include/eve/decoders.h).

## 1. Add it to your build

The library is plain CMake (3.16 or newer) and C++17; it compiles one C file (the vendored inflate), so the project enables C as well. Put it next to your sources, as a copy or a git submodule:

```cmake
add_subdirectory(3rdparty/unreal-eve)
target_link_libraries(my_emulator PRIVATE eve::emu)
```

or fetch it at configure time:

```cmake
include(FetchContent)
FetchContent_Declare(unreal_eve GIT_REPOSITORY https://github.com/alfishe/unreal-eve.git GIT_TAG v0.1.0)
FetchContent_MakeAvailable(unreal_eve)
target_link_libraries(my_emulator PRIVATE eve::emu)
```

or install it once and find it as a package:

```bash
cmake -S unreal-eve -B build && cmake --build build
cmake --install build --prefix /opt/unreal-eve
```

```cmake
# with /opt/unreal-eve on CMAKE_PREFIX_PATH
find_package(eve 0.1 REQUIRED)
target_link_libraries(my_emulator PRIVATE eve::emu)
```

The target is `eve::emu` in all three cases. It is a static library; the public headers are `eve/eve.h` (which includes `eve/decoders.h` and `eve/version.h`). A C host links it with the C++ driver (in CMake: `set_target_properties(my_host PROPERTIES LINKER_LANGUAGE CXX)`), as [`cmake/package-check`](../cmake/package-check) does.

### Options

| Option | Default | Meaning |
|---|---|---|
| `EVE_DECODER_INFLATE` | `BUILTIN` | zlib inflate for `CMD_INFLATE`: `BUILTIN` (vendored miniz `tinfl`) or `EXTERNAL` (the host passes one in `EveConfig.decoders`) |
| `EVE_DECODER_PNG` | `BUILTIN` | PNG for `CMD_LOADIMAGE`: `BUILTIN` (vendored `stb_image`) or `EXTERNAL` |
| `EVE_DECODER_JPEG` | `BUILTIN` | baseline JPEG for `CMD_LOADIMAGE` and M-JPEG video: `BUILTIN` (`stb_image`) or `EXTERNAL` |
| `EVE_SIMD` | `ON` | NEON / SSE2 kernels; `OFF` builds the plain C++ fallback, with the same pictures byte for byte |
| `EVE_WARNINGS_AS_ERRORS` | `OFF` | `-Werror` / `/WX` for the library's own sources |
| `EVE_BUILD_EXAMPLES` | `ON` stand-alone, `OFF` as a subproject | the example programs; `ctest` runs them |
| `EVE_INSTALL` | `ON` stand-alone, `OFF` as a subproject | install rules and the `eve` package files |

The public compile definitions `EVE_HAS_BUILTIN_INFLATE`, `EVE_HAS_BUILTIN_PNG` and `EVE_HAS_BUILTIN_JPEG` (0 or 1) tell the host at compile time which decoders it must supply; `EveGetBuildInfo()` reports the same at run time.

Nothing of the vendored decoders leaves the archive: their functions are renamed into the library's prefix or have internal linkage, so a host that links its own zlib or stb_image has no clashes. The `eve-check-symbols` target (and the `eve_symbols` test) checks with `nm` that the archive defines only `Eve*` and `EveLib::` symbols.

## 2. Create a chip

```c
EveConfig config = {0};
config.structSize = sizeof(config);     /* for later extension */
config.model = EVE_MODEL_FT812;         /* the only model */
config.externalClockHz = 8000000;       /* the crystal on the board */
config.romImage = rom;                  /* the FT81x ROM, or NULL */
config.romImageSize = romSize;
config.decoders = NULL;                 /* NULL: the built-in decoders */
EveChip* chip = EveCreate(&config);
if (chip == NULL)
    printf("%s\n", EveLastError());
```

`EveCreate` fails when a decoder kind is neither built in nor passed (see [§7](#7-decoders)) or the configuration is invalid; `EveLastError()` says why. `EveReset` is a power-on reset; `EveDestroy` frees the chip. Chips are independent: a host can run several, each from its own thread. One chip must not be called from two threads at once.

The chip starts as the real one does: asleep, on the internal oscillator. Software wakes it with host commands ([§3](#3-the-bus)).

## 3. The bus

The chip has an SPI port and nothing else; the library sees it as chip select plus a byte exchange:

```c
EveSelect(chip, 1);                     /* CS_N low: a transaction starts */
uint8_t miso = EveExchange(chip, mosi); /* one byte out, one byte in */
EveSelect(chip, 0);                     /* CS_N high: it ends */
```

Every FT812 transaction works as on the hardware: host commands (three bytes: command, parameter, 0), memory writes (address with bits `10` on top, then data, auto-increment) and reads (address, one dummy byte, two with `REG_SPI_WIDTH` bit 2, then data), `REG_CMDB_WRITE` as a FIFO port, the `RAM_CMD` wrap. A typical boot, as in [`examples/common/host.h`](../examples/common/host.h):

1. `CLKEXT`, `CLKSEL` (multiplier), `ACTIVE`;
2. poll `REG_ID` until it reads `0x7C`, then `REG_CPURESET` until 0;
3. the scan timing (`REG_HCYCLE` ... `REG_VSIZE`), a first display list, `REG_DLSWAP`;
4. `REG_PCLK` last: the scan starts with it.

Whether the host's emulated CPU drives the port bit by bit, byte by byte or through a DMA, it ends in these calls. Bus accesses take no chip time of their own: the host advances the chip ([§4](#4-time)) for the time its CPU spends.

A host that moves large blocks into graphics memory (a DMA copying textures, say) can hand over a run of 32-bit words at once: `EveWriteRamGWords(chip, address, words, count)` stores them exactly as `count` one-word write transactions would, and returns how many it wrote. It stops at the first word outside `RAM_G` (send that one as a transaction), and writes nothing while CS_N is low or the chip is not `ACTIVE`.

## 4. Time

The chip runs on its system clock: the external (or internal) clock times the `CLKSEL` multiplier, 48 MHz with an 8 MHz crystal and multiplier 6. The host advances it explicitly:

```c
EveAdvance(chip, systemClocks);
```

Everything happens inside that call, in order: lines are drawn as the scan reaches them, frames end, display lists swap, the coprocessor runs its commands, audio timing advances, interrupts rise. Nothing happens between calls, so the host decides the granularity.

**Keep the chip in step with the CPU.** Convert the CPU's time into system clocks with an exact ratio and carry the remainder, so nothing drifts over hours (example 06 has a `ClockBridge` for this):

```text
chip clocks = (cpu ticks × system clock Hz + remainder) / cpu Hz
```

Advance the chip to the CPU's present before every bus access; that is all the synchronisation the chip needs, since it only reacts to the bus and to time.

**Skip ahead when waiting.** `EveClocksToNextEvent` returns the clocks until the next moment the chip changes something the host can see without the bus (an `INT_N` change, a frame end, a coprocessor step, a timer), or `UINT64_MAX` when nothing is scheduled. A host whose CPU waits for the interrupt can jump there in one call instead of stepping.

**Clock changes.** `EveSystemClockHz` is 0 while the clock is stopped (sleep, standby, power down) and changes with `CLKSEL`; re-read it after host commands. `EveAdvance` does nothing while the clock is stopped. `EveTotalClocks` counts the clocks run since creation (it is not `REG_CLOCK`).

**Coprocessor time.** By default every coprocessor command completes as soon as it is in the ring, which is what most software expects: it writes commands and waits for `REG_CMD_READ` to reach `REG_CMD_WRITE`. Software that depends on how long the coprocessor takes - a host that measures it, races it, or feeds it while it works - can have the chip's own durations:

```c
EveSetCoprocessorTiming(chip, EVE_COPRO_TIMING_FIRMWARE);
```

Each command then takes the system clocks the FT81x firmware spends on it (one firmware instruction per clock), and the host sees what it would see on the chip, clock for clock:

- `REG_CMD_READ` moves when the firmware moves it: once a command, after its parameters and data are read (`CMD_MEMWRITE` after each data word, the media commands as they go); `REG_CMDB_SPACE` and `INT_CMDEMPTY` follow it. `REG_MEDIAFIFO_READ` moves as the firmware reads the media FIFO.
- Every emulated command is timed: display list words, the memory and matrix commands, text and fonts, the widgets, gradients, animations, snapshots, `CMD_LOGO`, `CMD_INFLATE`, and `CMD_LOADIMAGE` / video, whose time follows the compressed data.
- The wake from idle: the idle firmware looks at `REG_CMD_WRITE` 11 and 19 clocks after a command ends, then at longer intervals; a command starts when the next look sees it.
- Commands that arrive in pieces: a command whose parameters, string or data are not all in the ring does the work it can, waits, and goes on at the next look after the rest arrives.
- The background work between commands: the animations (`CMD_SPINNER`, `CMD_SCREENSAVER`, `CMD_SKETCH`), the trackers after `CMD_TRACK` and the `CMD_INTERRUPT` timer make the idle and wait loops longer, as on the chip; `CMD_SKETCH` sizes its line steps from `REG_CLOCK` as the firmware reads it.

Not counted yet: the JPEG block's own decoding time (`CMD_LOADIMAGE` of a JPEG and video take the firmware's time only), and video with `OPT_NOTEAR`, which on the chip waits for the scan.

The setting belongs to the host and is not saved in snapshots; switch it while the coprocessor is idle, or the command in flight finishes untimed. The coprocessor's steps are events for `EveClocksToNextEvent`, so a host can run to the next one without polling. [Example 09](../examples/09-firmware-timing) times a few commands both ways.

## 5. The picture

The host owns the frame buffer, ARGB8888:

```c
EveTiming t;
EveGetTiming(chip, &t);                 /* hsize, vsize, pixel clock, frame period, ... */
uint32_t* frame = calloc(t.hsize * t.vsize, 4);
EveSetOutput(chip, frame, t.hsize /* stride */, t.hsize, t.vsize, 1 /* drawing */);
```

- Each visible line is written as the scan passes it, so the buffer always holds the latest lines of the current frame over the rest of the previous one, as a display would. `EveCompletedFrames` counts frames scanned out completely: present the buffer when it increases.
- A mode larger than the capacity given is clipped. Call `EveSetOutput` again when software changes the mode (`EveGetTiming` reports the new size).
- `drawing = 0` keeps all timing (frames, swaps, interrupts, line costs as far as they are known) and draws nothing: for a host that does not show the chip's picture at the moment, or runs faster than real time.
- **Treat the buffer as read-only.** A line whose inputs did not change since the last frame is not drawn again: the library relies on the buffer still holding it. To draw over the picture, copy it first. A new buffer (or `drawing` switched) makes every line drawn again.

`REG_ROTATE`, `REG_SWIZZLE` and `REG_CSPREAD` are applied when the line is written, so the buffer shows what the panel would.

### Drawing on other threads

By default everything happens inside the host's calls, on the host's thread. Two optional settings move the drawing off it; neither changes a single pixel, line cost, metric, `REG_TAG` or `REG_TOUCH_TAG` value or interrupt, and neither is part of a snapshot.

- `EveSetDrawThreads(chip, n)` spreads a frame's lines over `n` threads (the calling one included, up to 64). For heavy scenes on a machine with spare cores.
- `EveSetAsyncDrawing(chip, 1, onFrame, user)` starts a renderer thread. The chip keeps its timing, coprocessor and registers on the host's thread and only queues what it would draw, with a copy of the inputs of that moment; the renderer draws into the frame buffer, at most two frames behind. `onFrame` (may be NULL) is called on the renderer thread when a frame is complete in the buffer. `EveFramesBarrier` waits until every queued frame is drawn; `EveFramesBarrierTo` waits for the frames queued up to an earlier point, so a host can present one frame late instead of waiting every frame. The calls that read the drawing (`EveSaveState`, `EveGetLineCost`, `EveGetFrameMetrics`, `EveProbePixel`, a read of `REG_TAG`) wait for the renderer by themselves. While the panel is pressed, the catch-up that hands the renderer the touch's line also waits for it, so the touch's tag and `INT_TAG` come at the same moment as on one thread. Turn it off before `EveDestroy` if `onFrame` uses the host's objects.

Both can be combined: the renderer then draws with `n` threads.

**Frames left undrawn.** `EveSetFrameDrop(chip, mode)` lets a host skip drawing the frames it will not show. A frame left undrawn keeps the frame buffer as the last drawn frame left it; everything else the drawing does still happens - the bitmap handles move on, `REG_TAG` and the touch's tag are looked up (their lines are drawn without being put out) - so the chip behaves the same, and the frames that are drawn are exactly those of a chip drawing every frame. Its line costs and frame metrics read `valid = 0`, and `onFrame` gets `drawn = 0`.

- `EVE_DRAW_REQUESTED`: only a frame starting after `EveRequestFrame(chip)` is drawn (one request, one frame) - for a host that knows which frames it presents.
- `EVE_DROP_WHEN_BEHIND`: with `EveSetAsyncDrawing` on, a frame that starts while the renderer still has two drawn frames to finish is not drawn, and does not make the host wait. A host running faster than the renderer draws (turbo, fast forward) keeps its speed and shows the frames the renderer manages.
- `EVE_DRAW_EVERY_FRAME` (the default) draws them all. `EveGetHostDrawStats` reports how long the drawing took on the host, per frame and per line: wall time and CPU time, never saved, different from run to run.

## 6. Interrupts, touch and sound

`EveIntAsserted(chip)` is the `INT_N` pin: 1 while `REG_INT_EN` is set and a flag of `REG_INT_FLAGS` is enabled in `REG_INT_MASK`. Software clears the flags by reading `REG_INT_FLAGS` over the bus, as on the board. Poll the pin after `EveAdvance`, or use `EveClocksToNextEvent` to know the next moment it can change.

**Touch.** The chip's touch panel is an ideal resistive one that the host presses:

```c
EveSetTouch(chip, x, y, 1200 /* REG_TOUCH_RZ: lower is firmer */); /* pressed at pixel (x, y) */
EveReleaseTouch(chip);                                              /* lifted */
```

- (x, y) is a pixel of the panel as wired, before `REG_ROTATE`. `REG_TOUCH_RAW_XY` reads it, `REG_TOUCH_RZ` the pressure, `REG_TOUCH_SCREEN_XY` the pixel through the transform `REG_TOUCH_TRANSFORM_A` ... `F` (identity after reset).
- `REG_TOUCH_TAG_XY` and `REG_TOUCH_TAG` are looked up when the scan draws the point's line, so they follow at the next frame, and only while the output draws (`EveSetOutput`'s `drawing` = 1). Released, they read `0x80008000` and 0.
- The trackers of `CMD_TRACK`, `CMD_SKETCH`, `CMD_CSKETCH` and `CMD_CALIBRATE` follow the touch. `CMD_CALIBRATE` needs each tap held 4 frames or more, as on the chip.
- Until the first call the touch registers are plain registers that keep what the host writes to them. The touch is part of the saved state.
- `REG_TOUCH_MODE` works as the datasheet says: 0 takes no readings, 1 one reading each time 1 is written, 2 one at each frame, 3 (the default) one whenever the touch changes and at each frame. A touch lighter than `REG_TOUCH_RZTHRESH` (`REG_TOUCH_RZ` above it) reads as none.
- Interrupts: `INT_TOUCH` when the panel is pressed, `INT_TAG` when `REG_TOUCH_TAG` changes, `INT_CONVCOMPLETE` after each reading. `REG_TOUCH_DIRECT_XY` is the reading in 10 bits (bit 31 set while released); `REG_TOUCH_DIRECT_Z1Z2` stays 0.
- In `STANDBY` and `SLEEP` the panel takes no readings and sets no flags, but a press holds INT_N low (`EveIntAsserted`) whatever the interrupt registers say, so the touch can wake the host. Not in `PWRDOWN`.

**Pins and backlight.** The host sees the chip's pins as a board would:

```c
EvePins pins;
EveGetPins(chip, &pins);
if (pins.changes != lastChanges) {               /* something changed since the last look */
    lastChanges = pins.changes;
    bool displayOn = (pins.direction & pins.level & EVE_PIN_DISP) != 0;
    /* backlight: pins.backlightDuty (0 off ... 128 full) at pins.backlightHz */
}
EveSetPinInputs(chip, EVE_PIN_GPIO2);            /* GPIO2 high on the board, if it is an input */
```

- `direction` and `level` hold GPIO0 ... GPIO3 (`EVE_PIN_GPIO0` ... `EVE_PIN_GPIO3`) and DISP (`EVE_PIN_DISP`); a bit set in `direction` is an output. An output reads back the level written, an input the level given by `EveSetPinInputs`.
- The legacy `REG_GPIO` / `REG_GPIO_DIR` (bits 0, 1, 7) and `REG_GPIOX` / `REG_GPIOX_DIR` (bits 0, 1, 15) are the same pins: a write to one shows in the other.
- `changes` counts the writes that change a direction, an output level or the backlight. The input levels are a board setting and are not saved with the state.

The chip has no capacitive engine (that is the FT811's and FT813's).

**Sound.** The chip makes its sound output as time advances: the sound effects (`REG_SOUND`, `REG_PLAY`; their instruments and percussion are in the ROM image) and the sample playback from `RAM_G` (`REG_PLAYBACK_*`), mixed into one mono stream of 16-bit samples at `EVE_AUDIO_SAMPLE_RATE` (48 000 Hz). The registers and `INT_SOUND` / `INT_PLAYBACK` move on the sample that changes them whether or not the host listens. To hear it:

```c
EveSetAudioOutput(chip, 48000);          /* keep up to one second of samples; 0 turns it off */
/* ... EveAdvance ... */
int16_t samples[1024];
size_t n = EveReadAudio(chip, samples, 1024);  /* the oldest first; 0 when none are left */
```

The buffer drops its oldest samples when the host does not read in time. Read after every frame or so and feed the sound card; the chip's clock, not the card's, sets the pace, so a host that runs the chip in real time resamples or pads as it would for any emulated sound chip. The samples kept are not part of the saved state; the sound engine is.

## 7. Decoders

`CMD_INFLATE`, `CMD_LOADIMAGE` and the video commands need a zlib inflater, a PNG decoder and a baseline JPEG decoder. The built-in ones are vendored miniz `tinfl` and `stb_image`. A host can replace any of them, or must supply one when the library was built with `EVE_DECODER_<kind>=EXTERNAL`:

```c
EveImageDecoder myPng = {MyProbe, MyDecode, myContext};
EveDecoders decoders = {sizeof(EveDecoders)};
decoders.png = &myPng;                  /* NULL fields: the built-in decoder */
config.decoders = &decoders;
```

The library checks everything the chip checks (sizes, formats, limits) itself and decides the bitmap layout; a decoder only decodes. Image decoders get the whole file at once: `Probe` reads the header, `Decode` writes the pixels in the layout `Probe` reported. The inflater streams, since `CMD_INFLATE` data arrives in ring-sized pieces; if its state is a plain block of bytes (`stateIsPlain = 1`) it is saved in snapshots as is, otherwise the library keeps the consumed input and replays it after a restore. `EveBuiltinInflate()`, `EveBuiltinPng()` and `EveBuiltinJpeg()` return the built-ins (NULL when not compiled in), so a host can wrap them, as example 05 does.

A host that never uses those commands but built without the decoders can pass stand-ins that refuse every stream (`EVE_DECODE_ERROR`): the coprocessor then faults on such a command as it does on invalid data. `examples/common/host.h` has them.

## 8. The ROM image

The FT81x ROM area `0x1E0000`–`0x2FFFFF` (1152 KB) holds the ROM fonts 16 to 34, the font table at `ROM_FONTROOT`, a few tables the coprocessor uses and the sound effects' instruments and percussion. The image is in [`rom/ft81x.rom`](../rom); the library does not embed it, the host loads it and passes it in `EveConfig.romImage`. Its contents belong to Bridgetek (the same image is contained in Bridgetek's own EVE emulator) and are not under the library's MIT license, see [rom/README.md](../rom/README.md). The library keeps the pointer, so the memory must outlive the chip. A shorter image is taken as the end of the area (`0x300000 - size` to `0x2FFFFF`).

Without the image the chip runs normally, but ROM reads return 0 (except the font table pointer), so `CMD_TEXT`, `CMD_NUMBER`, a display list that draws ROM font glyphs and `CMD_GRADIENT` draw nothing, and widgets lose their text, shading and round parts, `CMD_LOGO` its pictures, and the sound effects are silent (the playback still sounds). Example 04 loads `rom/ft81x.rom` (or the file `$EVE_ROM_PATH` names).

## 9. Snapshots

The chip's state is two parts:

- the **control state**, a fixed-size block (`EveStateSize`, fixed for the chip's lifetime): `EveSaveState(chip, buffer)` / `EveLoadState(chip, buffer, size)`;
- **eight memory regions** the host reads and writes in place: `EveRegionCount`, `EveGetRegion(chip, i, &region)` gives each one's name (`RAM_G`, `DL0`, `DL1`, `REG`, `CMD`, `SPECIAL`, `SCREENSHOT`, `INFLIGHT`), base, size and dirty bits.

To save: `EveSaveState` and copy every region. To restore: copy every region back, call `EveMemoryRestored`, then `EveLoadState`; it returns 0 on success and refuses a block of another version or chip (see `EveLastError`).

**Incremental snapshots.** Each region has one dirty bit per 4 KB page, set by every write into it, from the host or the coprocessor. `EveClearDirty` clears them; a host that saves often copies only the dirty pages since the last save.

**Operations in flight.** The control state includes the coprocessor's position inside the command it is running; `INFLIGHT` holds what a long operation needs (an image file being collected, the inflater's state or input). A snapshot taken anywhere - in the middle of an inflate, an image, a video frame, a display list line - resumes exactly.

The frame buffer is the host's and is not part of the state; after a restore the next frame is drawn completely. A host that keeps one frame buffer per snapshot gives the restored one with `EveSetOutputAfterLoad` instead of `EveSetOutput`: the lines the loaded frame still owes then go into that buffer, not into the one it replaces.

**Where a snapshot loads.** The control state is the library's own structure, saved as it lies in memory. It loads into the same library version built for the same kind of platform (byte order, 32 or 64 bit, compiler ABI); a block from another version or model is refused. Keep snapshots together with the build that made them.

## 10. Inspection

These calls never change the chip:

| Call | Gives |
|---|---|
| `EvePeek(chip, address)` | a byte of memory or a register, without side effects (no clear-on-read) |
| `EveGetDisplayList(chip, active, words, max)` | the active or the pending display list |
| `EveDisassemble(word, text, size)` | a display list word as text: `BEGIN(POINTS)`, `VERTEX2F(1280, 3840)` |
| `EveGetCoprocessor(chip, &view)` | ring pointers, phase (idle, executing, waiting, fault, reset), the command in progress and its remaining cost, the fault reason, the matrix, font table, colors, media FIFO |
| `EveGetLineCost(chip, line, &cost)` | a line's display list commands, fill clocks, total and budget |
| `EveGetFrameMetrics(chip, &metrics, lineClocks, max)` | the last completed frame: worst line, total, lines over the warning threshold and over the budget, optionally every line's cost |
| `EveFrameLinesPassed(chip)` | how far the scan is into the current frame |
| `EveSetLineBudgetMargin(chip, percent)` | the warning threshold, a percentage below the budget (host setting, not chip state) |
| `EveProbePixel(chip, x, y, &source)` | which display list command last wrote a pixel, the primitive, bitmap handle and cell, the sampled address, tag and stencil |
| `EveGetHostDrawStats(chip, &last, &summary, lineNs, max)` | the host's own drawing time (not chip state): the last frame and its worst line, and since `EveResetHostDrawStats` the frame count, total and dearest frame |
| `EveWalkDisplayList(chip, active, onStep, user)` | the shown or the pending list walked as a line walks it (calls, macros, saved contexts), each word with its state: the vertex position, translate, transform, handle and its bitmap source, layout and size; returns why the walk stopped |
| `EveWalkDisplayListWords(chip, words, count, macro0, macro1, onStep, user)` | the same walk over a list the host kept (`EveGetDisplayList` words) |

Three observers tell the host what happens, on the thread that advances the chip (never the renderer), in order; a callback may read the chip but must neither write it nor move its time. They are host settings, not saved with the state, kept across `EveReset`; a NULL callback turns one off:

- `EveSetSwapObserver(chip, onSwap, user)`: each display list swap when it is asked for (by the host or the coprocessor; `CMD_SWAP` with firmware timing at its write's clock) and when it is applied (at a line's end, at the frame event, or at once with no picture scanned), and whether the shown words changed.
- `EveSetRamGWriteObserver(chip, onWrite, user)`: every byte the host or the coprocessor stores into `RAM_G`, with the clock of the store. With `EveWalkDisplayList` a host finds writes into the bitmaps a list shows.
- `EveSetRamGAccessTracking(chip, 1)` and `EveGetRamGAccess(chip, &access)`: per frame, the 256-byte `RAM_G` blocks the drawing read (the texels, palettes and fonts each line sampled) and those the host and the coprocessor wrote; a block both read and written in one frame is a hazard (the write may land before or after the scan reaches it). While on, every line is drawn (no kept or repeated lines), which costs time.

A line's budget is the clocks the chip has for it (`REG_HCYCLE` × `REG_PCLK`); a display list that needs more than that would tear or drop lines on the hardware, so a debugger can flag it before it is run on a board.

## 11. Files

| Path | What |
|---|---|
| `include/eve/` | the public API: `eve.h`, `decoders.h`, `version.h` |
| `src/` | the library: one source per part (`eve-spi`, `eve-registers`, `eve-timing`, `eve-dl`, `eve-async`, `eve-raster`, `eve-bitmap`, `eve-pixel`, `eve-output`, `eve-copro*`, `eve-touch`, `eve-pins`, `eve-audio`, `eve-state`, `eve-debug`, `eve-decoders`); `eve-tunables.h` holds every choice the documents leave open |
| `vendor/` | the built-in decoders (miniz `tinfl`, `stb_image`) |
| `rom/` | the FT81x ROM image (Bridgetek's, see its README) |
| `cmake/` | the symbol check, the package files and the package test |
| `examples/` | the example programs and the small host they share |
