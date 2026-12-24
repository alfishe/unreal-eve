# Performance

## How fast

Measured by replaying bus captures of real software - every byte the program sent to the chip, with the chip's answers - through the library with drawing on, and comparing the CPU time spent with the time the chip itself took. A real-time factor of 1.0 means one host core just keeps up with the chip.

| Workload | Real-time factor, one core |
|---|---|
| R-Type (TS-Conf, 1024 × 768 at 59 Hz), loading to the title screen | 26.0× |
| R-Type, six minutes of play | 18.5× |
| Zuma (TS-Conf), play | 21.4× |
| SDK demo: whole pixels added (`ONE` / `ONE`) over the full screen | 2.9× |
| SDK demo: ROM-layout bitmaps and gradients | 3.8× |

Release build, Apple M1 Ultra, measured on the code of this release. The games' pictures - scaled full-screen RGB565 and paletted backgrounds, a tiled layer, sprites, alpha masks drawn through blend modes - are drawn in a few percent of a core; the heaviest SDK demos, which redraw the whole screen through several blending passes every frame, still run about three times faster than the chip.

Every capture replays with every answer byte, every frame count and every picture equal across the NEON, SSE2 and plain C++ (`EVE_SIMD=OFF`) builds.

## Against Bridgetek's emulator

Still scenes frozen from the R-Type and Zuma captures were composed over and over by both
emulators. This library drew every line of every frame on one thread, with no lines kept,
so the figures below are its worst case. Bridgetek's `bt8xxemu.dll` 5.1.26, from the EVE
Emulator package, draws on its own threads against the wall clock and never runs faster
than the screen refresh, so 1.00x is the most it can show. It was made to redraw every
frame. The setup was Windows 10 on an AMD Ryzen Threadripper PRO 3975WX (32 cores) with
nothing else running, 1024 × 768 at 59.08 Hz.

| Scene | unreal-eve, one thread | bt8xxemu, one graphics thread | bt8xxemu, multithreaded |
|---|---|---|---|
| R-Type play, frame 6000 | 2.13x real time | 1.00x | 1.00x |
| R-Type play, frame 15000 | 2.05x | 1.00x | 1.00x |
| Zuma play, frame 9000 | 5.97x | 1.00x | 1.00x |
| Zuma play, frame 14000 | 3.27x | **0.97x** | 1.00x, using 2.2 cores |

- **unreal-eve keeps two to six times real time in reserve on one core.** That is before
  the unchanged lines are skipped, which in a running game is most of the screen.
- **The DLL only just keeps up, even on a fast idle workstation.** With one graphics
  thread it already falls behind on the heavier Zuma scene.
- **On a server busy with other work the DLL fell to 0.4-0.7x real time.** That was a
  44-core Xeon. unreal-eve stayed above real time there.
- **Where the DLL finished drawing a frame, both pictures differ from the stored one by the
  same number of pixels.** Now and then the DLL returns a frame caught in the middle of
  drawing.

## Where the speed comes from

The FT812 runs its display list again for every line, and so does the library ([architecture.md §3](architecture.md#3-drawing)). Doing that naively takes more than one host core for a 1024 × 768 game. The work saved, in the order it matters:

1. **Lines that did not change are not drawn.** A line remembers what it was drawn from: the display list steps that reached it, the `RAM_G` pages they read, the registers that affect drawing. When none of them changed, the line stays as it is in the frame buffer. In a game most of the screen is static from one frame to the next.
2. **The display list is interpreted once per frame**, not once per line: the first walk is recorded as drawing steps with their graphics context, and later lines replay the steps that reach them. Points, lines and rectangles only reach the lines near them.
3. **Fast paths** for the common cases - bitmaps under axis-aligned and rotated transforms, every format through decode tables (16-bit formats drawn at one texel per pixel decoded with shifts), `REPEAT`, palettes (decoded once and kept while their bytes in `RAM_G` stay unwritten), filled spans of shapes (points, lines and rounded corners blended as runs, a point's fully covered core filled at once), bitmaps under `BORDER` cut to the texture before decoding, bitmaps magnified vertically reusing the texels decoded on the line before, the default blend and every other pair of blend factors and color mask in SIMD, the output conversion, a line's buffers left unset at its start when the list's opening `CLEAR` overwrites them - each bit-exact with the general path.
4. **SIMD kernels** (NEON, SSE2) for blending (bilinear and source-alpha four pixels at a time on SSE2), modulation and the output conversion (runs of opaque or transparent texels skip the blend arithmetic), with a plain C++ twin that gives the same bytes.

What stays costly is what the chip itself finds costly: full-screen blending in several passes, bilinear filtering of large bitmaps, and pictures that change on every line of every frame.

## Using less

- `EveSetOutput(..., drawing = 0)` keeps all timing and draws nothing: a host that is not showing the chip's picture at the moment (another video mode, fast-forward, a headless test) pays almost only for the coprocessor and the timing.
- `EveSetFrameDrop` leaves the frames the host does not show undrawn, on request or while the renderer is behind ([usage.md](usage.md#drawing-on-other-threads)). It saves the drawing of frames whose picture changed: with every fourth frame drawn, the game captures used for the figures above took 44-46 % fewer cycles in total (Zuma, R-Type), and 11 % for one that changes its picture rarely, since unchanged lines cost little anyway.
- Let the chip run in large steps. `EveAdvance` is cheap to call often, but a host that advances clock by clock spends its time in the calls; advance to the CPU's present before each bus access and to `EveClocksToNextEvent` while waiting ([usage.md §4](usage.md#4-time)).
- Move the drawing off the emulation thread when cores are free: `EveSetAsyncDrawing` draws on a renderer thread while the host goes on, `EveSetDrawThreads` splits a frame's lines between threads. The figures above are for one thread; the picture is the same either way ([usage.md](usage.md#drawing-on-other-threads)).
- Do not touch the frame buffer: a host that clears or draws into it forces nothing to be redrawn but sees a mixed picture, and a new buffer each frame defeats the kept lines.
