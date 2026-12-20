# unreal-eve

**An emulator of the FT812 EVE graphics controller as a small C++17 library with a plain C API. It draws line by line as the beam scans, times everything in the chip's own clocks, and saves snapshots that resume exactly, even in the middle of a coprocessor command.**

The FT812 (Bridgetek / FTDI EVE) is a display controller with its own display list processor, a coprocessor with a command ring, 1 MB of graphics memory and an SPI host port. unreal-eve emulates it from that port inwards: the host machine talks to it byte by byte over SPI, advances its clock, watches its interrupt pin and gets the picture in a frame buffer it owns.

It is the first third-party FT812 emulation that really works and is fast. It first appeared in October 2026 (first commit 2026-10-02) as the TS-Conf VDAC2 card of the [Unreal-NG](https://github.com/alfishe/unreal-ng) ZX Spectrum emulator; FT812 emulation in other emulators came after that and most likely derives from this work. The library knows nothing about the Spectrum: it fits any emulator, test bench or tool that needs an FT812.

Status: **v0.1.0**, first public release.

## What you get

A fully controlled FT812: your emulator owns the clock, the SPI bus, the interrupt pin and the frame buffer. The chip advances only when you advance it, draws line by line in step with the beam, and saves and restores its whole state at any moment. No wall clock, no hidden timing, and no threads unless you ask for them: drawing can optionally run on a renderer thread and on several line threads, with the very same picture ([docs/usage.md](docs/usage.md#drawing-on-other-threads)).

It is a small C++17 library with a plain C API that builds on Linux, macOS and Windows (GCC, Clang, MSVC, MinGW), and gives the same pixels on every one of them. It is fast: one core draws a 1024 × 768 game about twenty times faster than the real chip ([docs/performance.md](docs/performance.md)). The vendor's own emulator, by comparison, is a Windows-only DLL that runs on its own threads against the wall clock: composing the same game scenes, it at best just keeps pace with the real chip on a fast 32-core workstation and falls behind on heavier scenes or a busy machine, while unreal-eve has two to six times real time to spare on one core ([docs/performance.md](docs/performance.md#against-bridgeteks-emulator)).

Coprocessor commands complete at once by default, or, with one call, take the clocks the chip's own firmware spends on them: `REG_CMD_READ` moves when it would move on the chip, clock for clock, including the wake from idle and commands that arrive in pieces ([docs/usage.md](docs/usage.md#4-time), [example 09](examples/09-firmware-timing)).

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

[docs/usage.md](docs/usage.md) explains each step; [examples/](examples) has ten complete programs, from a minimal C host to snapshots, the debugger calls and the sound.

## The ROM image

The FT81x ROM holds the built-in fonts (16 to 34) and a few tables the coprocessor and the sound use (the `CMD_GRADIENT` ramp, the `CMD_LOGO` pictures, the instruments and percussion of the sound effects). The image is in [`rom/ft81x.rom`](rom) (1152 KB, `0x1E0000`–`0x2FFFFF`); pass it in `EveConfig.romImage`. Without it the chip runs normally, but ROM reads return 0, so text, gradients and round widgets (dial, gauge, clock) are not drawn properly and the sound effects are silent. The ROM is Bridgetek's work and all rights in it belong to Bridgetek; the same image is contained in Bridgetek's own EVE emulator. It is not covered by the MIT license: see [rom/README.md](rom/README.md) and [docs/usage.md](docs/usage.md#8-the-rom-image).

## Scope

- **FT812 only.** The rest of the EVE family (FT80x, FT810 / 811 / 813, BT81x) is not emulated or tested.
- **Touch:** the FT812's resistive panel, an ideal one, that the host presses and releases (`EveSetTouch` / `EveReleaseTouch`); the touch registers, `REG_TOUCH_TAG`, `CMD_TRACK`'s trackers, `CMD_SKETCH`, `CMD_CSKETCH`, `CMD_CALIBRATE` and `CMD_TOUCH_TRANSFORM` follow it ([docs/usage.md](docs/usage.md#6-interrupts-touch-and-sound)). `REG_TOUCH_MODE`, `REG_TOUCH_RZTHRESH`, `REG_TOUCH_DIRECT_XY` and the touch interrupts work as the datasheet says. In `STANDBY` and `SLEEP` a press holds INT_N low, so the touch can wake the host.
- **Pins:** `EveGetPins` reports GPIO0 ... GPIO3 and DISP (directions and levels) and the backlight (`REG_PWM_DUTY`, `REG_PWM_HZ`) with a count of changes; `EveSetPinInputs` gives the levels of the pins that are inputs ([docs/usage.md](docs/usage.md#6-interrupts-touch-and-sound)).
- **Sound:** the sound effects and the sample playback, mixed sample for sample at 48 kHz; the host reads the output with `EveReadAudio` ([docs/usage.md](docs/usage.md#6-interrupts-touch-and-sound)).
- **Not computed:** `REG_TAP_CRC` (reads 0).
- **Open:** a few behaviours the FT812 documents do not settle (the line budget overhead, the JPEG block's own time, ...). Each is a named constant with the choice made, listed in [docs/behaviour.md](docs/behaviour.md).

## Documentation

| | |
|---|---|
| [docs/usage.md](docs/usage.md) | putting the library into a host: build, configuration, bus, time, picture, interrupts, decoders, ROM, snapshots, inspection |
| [docs/examples.md](docs/examples.md) | the ten example programs |
| [docs/architecture.md](docs/architecture.md) | how the library works inside |
| [docs/behaviour.md](docs/behaviour.md) | what is emulated, what is not, and the choices where the documents are silent |
| [docs/performance.md](docs/performance.md) | how fast it is and why |
| [include/eve/eve.h](include/eve/eve.h), [include/eve/decoders.h](include/eve/decoders.h) | the API, commented |

## License

MIT, see [LICENSE](LICENSE), for the library's own code. The ROM image in [`rom/`](rom) belongs to Bridgetek and is not under this license ([rom/README.md](rom/README.md)). The built-in decoders are vendored [miniz](https://github.com/richgel999/miniz) (`tinfl`, MIT) and [stb_image](https://github.com/nothings/stb) (MIT / public domain), see [vendor/README.md](vendor/README.md); a host can replace them with its own.
