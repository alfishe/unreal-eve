# 01 — the C API

A complete host in one C file, with no helpers: read it first. It creates a chip, wakes it up with host commands, sets a 640 × 480 mode, writes a display list straight into `RAM_DL`, swaps it in and runs the chip until a frame has been drawn into a frame buffer the program owns.

## How it works

1. `EveGetBuildInfo` reports the version and which decoders were built in.
2. `EveCreate` with an 8 MHz external clock and no ROM image (nothing here needs fonts).
3. Host commands over SPI: `CLKEXT`, `CLKSEL` with multiplier 6 (48 MHz), `ACTIVE`; then `REG_ID` is polled until it reads `0x7C` and `REG_CPURESET` until 0, advancing the chip between polls.
4. The scan timing registers, then `REG_PCLK` = 2: the scan starts, 24 MHz pixel clock.
5. `EveGetTiming` gives the picture size and frame period; `EveSetOutput` hands the library a buffer of that size.
6. The display list - a dark blue background, a red and a green rectangle - is written word by word into `RAM_DL`; `REG_DLSWAP` = 2 swaps it in at the end of the frame.
7. `NextFrame` runs the chip event by event (`EveClocksToNextEvent`) until `EveCompletedFrames` increases: once for the swap, once for a whole frame drawn with the new list.
8. Four pixels are checked, the picture is written as a PPM file.

## Output

```
library 0.1.0, built-in inflate 1, PNG 1, JPEG 1
system clock 48000000 Hz
mode 640 x 480, pixel clock 24000000 Hz, frame 838400 clocks
frames scanned out: 2
wrote c_api.ppm
ok
```

`c_api.ppm`: the two rectangles, the green one over the red one where they overlap.

See [docs/examples.md](../../docs/examples.md) for all examples and [docs/usage.md](../../docs/usage.md) for the API.
