# Examples

Ten small programs in [`examples/`](../examples), each one `main` that drives the chip the way a host would, with every step commented. They double as smoke tests: each checks what it produced (pixels, checksums, counts) and exits non-zero when something is off. Every folder has a README with what the program shows and what it prints.

## Build and run

The examples are built by default when unreal-eve is the top-level CMake project:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build        # every example, the symbol check and the package check
```

Under `add_subdirectory` pass `-DEVE_BUILD_EXAMPLES=ON`. Each example builds into its own folder under `build/examples/`, named `example_` plus the folder name without its number (`example_display_list`). Pictures are written into the current directory; under `ctest`, next to the executable:

```bash
cd build/examples/02-display-list
./example_display_list        # -> display_list.bmp
```

With a multi-configuration generator (Visual Studio, Xcode) the executable sits in a per-configuration subfolder and `ctest` needs `-C Release`.

Example 04 also draws text and a gradient with the FT81x ROM image: `rom/ft81x.rom` of this repository, or the file `EVE_ROM_PATH` names ([usage.md §8](usage.md#8-the-rom-image)). Without an image it skips them and checks the rest.

## The programs

| # | Example | Shows | API | Output |
|---|---|---|---|---|
| 01 | [01-c-api](../examples/01-c-api) | the whole path in plain C: create, wake up, mode, display list, one frame | `EveCreate`, `EveSelect`, `EveExchange`, `EveAdvance`, `EveGetTiming`, `EveSetOutput`, `EveCompletedFrames` | `c_api.ppm` |
| 02 | [02-display-list](../examples/02-display-list) | points, lines, strips, rounded rectangles, edge strips, blending, scissor, stencil, `CALL` / `RETURN` | display list words in `RAM_DL`, `REG_DLSWAP` | `display_list.bmp` |
| 03 | [03-bitmaps](../examples/03-bitmaps) | RGB565, PALETTED565 and L8 bitmaps written over SPI; scaling with `NEAREST` and `BILINEAR`, `REPEAT` | bitmap handles, `BITMAP_TRANSFORM` | `bitmaps.bmp` |
| 04 | [04-coprocessor](../examples/04-coprocessor) | the command ring: `CMD_INFLATE`, `CMD_GETPTR`, `CMD_MEMCRC`, `CMD_MEMSET`, the matrix commands; text and gradient with the ROM; a fault and the recovery | `REG_CMDB_WRITE`, `REG_CMDB_SPACE`, `EveGetCoprocessor` | `coprocessor.bmp` |
| 05 | [05-images-decoders](../examples/05-images-decoders) | `CMD_LOADIMAGE` of a PNG, with the built-in decoder and with a decoder of the host | `EveDecoders`, `EveBuiltinPng` | `loadimage.bmp` |
| 06 | [06-host-loop](../examples/06-host-loop) | the chip in an emulator's main loop: exact CPU-to-chip clock conversion, catching up before bus accesses, waiting for `INT_N` with `EveClocksToNextEvent`; drawing on and off | `EveIntAsserted`, `EveClocksToNextEvent`, `EveSetOutput(drawing = 0)` | `host_loop.bmp` |
| 07 | [07-save-restore](../examples/07-save-restore) | a snapshot in the middle of an animation, a rewind with identical frames; dirty pages | `EveSaveState`, `EveGetRegion`, `EveMemoryRestored`, `EveLoadState`, `EveClearDirty` | console |
| 08 | [08-inspection](../examples/08-inspection) | the debugger calls: side-effect-free reads, the display list disassembled, the coprocessor, line costs, who drew a pixel | `EvePeek`, `EveGetDisplayList`, `EveDisassemble`, `EveGetCoprocessor`, `EveGetFrameMetrics`, `EveGetLineCost`, `EveProbePixel` | console |
| 09 | [09-firmware-timing](../examples/09-firmware-timing) | coprocessor time: how long commands take with the firmware's timing and instantly; a command whose parameter comes later | `EveSetCoprocessorTiming`, `EveClocksToNextEvent`, `EveTotalClocks` | console |
| 10 | [10-sound](../examples/10-sound) | the sound effects and sample playback, their interrupts, the output taken every frame into a WAV file | `EveSetAudioOutput`, `EveReadAudio` | `sound.wav` |

## The shared host

Examples 02 to 08 build on three headers in [`examples/common`](../examples/common):

- [`ft812.h`](../examples/common/ft812.h): the FT812 as software sees it - memory map, registers, host commands, display list words (`BEGIN(POINTS)`, `VERTEX2F(x, y)`, ...) and coprocessor commands, named as in the FT81x programming guide. The library does not need these; a host program does.
- [`host.h`](../examples/common/host.h): `example::Host`, a few lines over the C API each: SPI transactions, the boot sequence, a frame buffer, `NextFrame`, the coprocessor ring through `REG_CMDB_WRITE`, `LoadRom` (`$EVE_ROM_PATH`, else the repository's `rom/ft81x.rom`). It is meant to be read and copied.
- [`bmp.h`](../examples/common/bmp.h) writes a frame as a BMP file; [`stored_zlib.h`](../examples/common/stored_zlib.h) makes a zlib stream without a compressor (stored blocks) and computes CRC-32, for `CMD_INFLATE`, `CMD_LOADIMAGE` and `CMD_MEMCRC`.

Example 01 uses none of them: it is a complete host in one C file.
