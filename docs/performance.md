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

## Where the speed comes from

The FT812 runs its display list again for every line, and so does the library ([architecture.md §3](architecture.md#3-drawing)). Doing that naively takes more than one host core for a 1024 × 768 game. The work saved, in the order it matters:

1. **Lines that did not change are not drawn.** A line remembers what it was drawn from: the display list steps that reached it, the `RAM_G` pages they read, the registers that affect drawing. When none of them changed, the line stays as it is in the frame buffer. In a game most of the screen is static from one frame to the next.
2. **The display list is interpreted once per frame**, not once per line: the first walk is recorded as drawing steps with their graphics context, and later lines replay the steps that reach them. Points, lines and rectangles only reach the lines near them.
3. **Fast paths** for the common cases - bitmaps under axis-aligned and rotated transforms, every format through decode tables, `REPEAT`, palettes, filled spans of shapes, the default blend and the usual masking blends, the output conversion - each bit-exact with the general path.
4. **SIMD kernels** (NEON, SSE2) for blending, modulation and the output conversion, with a plain C++ twin that gives the same bytes.

What stays costly is what the chip itself finds costly: full-screen blending in several passes, bilinear filtering of large bitmaps, and pictures that change on every line of every frame.

## Using less

- `EveSetOutput(..., drawing = 0)` keeps all timing and draws nothing: a host that is not showing the chip's picture at the moment (another video mode, fast-forward, a headless test) pays almost only for the coprocessor and the timing.
- Let the chip run in large steps. `EveAdvance` is cheap to call often, but a host that advances clock by clock spends its time in the calls; advance to the CPU's present before each bus access and to `EveClocksToNextEvent` while waiting ([usage.md §4](usage.md#4-time)).
- Do not touch the frame buffer: a host that clears or draws into it forces nothing to be redrawn but sees a mixed picture, and a new buffer each frame defeats the kept lines.
