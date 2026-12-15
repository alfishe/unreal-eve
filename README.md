# unreal-eve

**An emulator of the FT812 EVE graphics controller as a small C++17 library with a plain C API. It draws line by line as the beam scans, times everything in the chip's own clocks, and saves snapshots that resume exactly, even in the middle of a coprocessor command.**

The FT812 (Bridgetek / FTDI EVE) is a display controller with its own display list processor, a coprocessor with a command ring, 1 MB of graphics memory and an SPI host port. unreal-eve emulates it from that port inwards: the host machine talks to it byte by byte over SPI, advances its clock, watches its interrupt pin and gets the picture in a frame buffer it owns.

It was written for the [Unreal-NG](https://github.com/alfishe/unreal-ng) ZX Spectrum emulator, where it is the TS-Conf VDAC2 card, and it knows nothing about that machine: it fits any emulator, test bench or tool that needs an FT812.

**History.** This is the first third-party FT812 emulation that really works and is fast. It first appeared as part of the [Unreal-NG](https://github.com/alfishe/unreal-ng) emulator; FT812 emulation in other emulators came later, as a result of analysing this work.

Status: **v0.1.0**, first public release.

## What you get

| | Why it matters | How |
|---|---|---|
| **Drawing in step with the beam** | Software that changes memory, registers or the display list while the picture is drawn looks as on the hardware | The display list runs line by line from live memory as each line comes due; a line's cost is counted against the clocks the chip has for it |
| **Exact timing** | Programs that wait for frames, swaps, the coprocessor or interrupts run as on the board | Everything in system clocks: scan timing, frame and swap events, `INT_N`, the coprocessor, audio timing; `EveClocksToNextEvent` lets the host skip to the next event instead of polling |
| **The whole graphics engine** | Pictures match the chip, not an approximation | Every FT81x display list command, antialiased points, lines and rectangles, edge strips, every FT812 bitmap format, NEAREST / BILINEAR, wrapping, palettes, the per-pixel pipeline (scissor, alpha test, stencil, blend, color mask, tag), all eight `REG_ROTATE` orientations, `REG_SWIZZLE`, `REG_CSPREAD` |
| **The coprocessor** | SDK programs and games run unchanged | The command ring and `REG_CMDB_WRITE`, faults and recovery, memory commands, `CMD_INFLATE`, matrices, `CMD_TEXT` / `CMD_NUMBER` with the ROM fonts, `CMD_GRADIENT`, `CMD_LOADIMAGE` (PNG, JPEG), the media FIFO, `CMD_PLAYVIDEO` / `CMD_VIDEOFRAME` (M-JPEG AVI) |
| **Snapshots** | Save states, rewind and replays that do not drift | A fixed-size control state plus seven memory regions with dirty-page bits for incremental saves; an operation in flight (a half-inflated stream, a half-decoded image) continues exactly after a restore |
| **Same pixels everywhere** | Captures and tests compare byte for byte across machines | Integer pixel arithmetic, no fused multiply-add; the NEON / SSE2 kernels and the plain C++ fallback give identical pictures |
| **Speed** | The chip costs a fraction of a host core | Fast paths for the common cases, each bit-exact with the general path; lines that did not change are not drawn again; one core draws a 1024 × 768 game about twenty times faster than the chip runs ([docs/performance.md](docs/performance.md)) |
| **Debugger hooks** | See what the chip is doing | Side-effect-free reads, display list disassembly, coprocessor view, per-line cost and frame budget metrics, "which command drew this pixel" |
| **Portable** | Builds where your emulator builds | C++17, a plain C API, no globals (one thread-local error string), no threads; zero warnings under GCC, Clang, Apple Clang, MSVC and MinGW |

## Quick start

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build        # runs the examples
```

In your own CMake project:

```cmake
add_subdirectory(3rdparty/unreal-eve)
target_link_libraries(my_emulator PRIVATE eve::emu)
```

The smallest host:

```c
#include "eve/eve.h"

EveConfig config = {0};
config.structSize = sizeof(config);
config.model = EVE_MODEL_FT812;
config.externalClockHz = 8000000;     /* the crystal on your board */
config.romImage = rom;                /* optional: the FT81x ROM, for fonts */
config.romImageSize = romSize;
EveChip* chip = EveCreate(&config);

uint32_t frame[800 * 600];            /* the host owns the picture */
EveSetOutput(chip, frame, 800, 800, 600, 1);

/* your CPU emulation, on every SPI access: */
EveAdvance(chip, clocksSinceLastCall);   /* catch the chip up to the CPU */
EveSelect(chip, 1);                      /* CS_N low */
uint8_t miso = EveExchange(chip, mosi);  /* one byte each way */
EveSelect(chip, 0);
int irq = EveIntAsserted(chip);          /* the INT_N pin */
```

[docs/usage.md](docs/usage.md) explains each step; [examples/](examples) has eight complete programs, from a minimal C host to snapshots and the debugger calls.

## The ROM image

The FT81x ROM holds the built-in fonts (16 to 34) and a few tables the coprocessor uses (the `CMD_GRADIENT` ramp). The image is in [`rom/ft81x.rom`](rom) (1152 KB, `0x1E0000`–`0x2FFFFF`); pass it in `EveConfig.romImage`. Without it the chip runs normally, but ROM reads return 0, so text and gradients draw nothing. The ROM is Bridgetek's work and all rights in it belong to Bridgetek; the same image is contained in Bridgetek's own EVE emulator. It is not covered by the MIT license: see [rom/README.md](rom/README.md) and [docs/usage.md](docs/usage.md#8-the-rom-image).

## Scope

- **FT812 only.** The rest of the EVE family (FT80x, FT810 / 811 / 813, BT81x) is not emulated or tested.
- **Not emulated:** the widgets (`CMD_BUTTON`, `CMD_KEYS`, `CMD_SLIDER`, ...), `CMD_SNAPSHOT*`, `CMD_SKETCH`, the spinner, screensaver and logo (they fault the coprocessor), touch, NOR flash, audio samples (audio *timing* is emulated), `REG_RENDERMODE` 1, `REG_TAP_CRC`.
- **Open:** a few behaviours the FT812 documents do not settle (coprocessor command durations, the line budget overhead, ...). Each is a named constant with the choice made, listed in [docs/behaviour.md](docs/behaviour.md).

## Documentation

| | |
|---|---|
| [docs/usage.md](docs/usage.md) | putting the library into a host: build, configuration, bus, time, picture, interrupts, decoders, ROM, snapshots, inspection |
| [docs/examples.md](docs/examples.md) | the eight example programs |
| [docs/architecture.md](docs/architecture.md) | how the library works inside |
| [docs/behaviour.md](docs/behaviour.md) | what is emulated, what is not, and the choices where the documents are silent |
| [docs/performance.md](docs/performance.md) | how fast it is and why |
| [include/eve/eve.h](include/eve/eve.h), [include/eve/decoders.h](include/eve/decoders.h) | the API, commented |

## License

MIT, see [LICENSE](LICENSE), for the library's own code. The ROM image in [`rom/`](rom) belongs to Bridgetek and is not under this license ([rom/README.md](rom/README.md)). The built-in decoders are vendored [miniz](https://github.com/richgel999/miniz) (`tinfl`, MIT) and [stb_image](https://github.com/nothings/stb) (MIT / public domain), see [vendor/README.md](vendor/README.md); a host can replace them with its own.
