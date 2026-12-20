# How unreal-eve works

This page describes the library from the inside: what a chip is made of, how time moves, how a picture is drawn, how the coprocessor runs, and how the state is kept so that a snapshot resumes exactly. [usage.md](usage.md) covers the API from the host's side.

## 1. The chip as a model

```mermaid
flowchart LR
    H["host<br/>EveSelect / EveExchange"] --> S["SPI front end<br/>eve-spi"]
    S --> M["memory and registers<br/>eve-memory, eve-registers"]
    M --> C["coprocessor<br/>eve-copro*"]
    C --> M
    T["EveAdvance<br/>eve-timing"] --> C
    T --> D["display list engine<br/>eve-dl, eve-raster, eve-bitmap, eve-pixel"]
    M --> D
    D --> O["output stage<br/>eve-output"]
    O --> F["host frame buffer"]
    T --> I["INT_N, frame and swap events"]
```

A chip (`EveChip`) has three kinds of data:

- **Memory regions**: `RAM_G` (1 MB), the two display list buffers `DL0` / `DL1`, the registers `REG`, the command ring `CMD`, the `SPECIAL` page (media FIFO pointers and the other registers outside `RAM_REG`), `SCREENSHOT` (the line `REG_RENDERMODE` 1 captures) and `INFLIGHT`, the working memory of long coprocessor operations. Every write goes through one path that marks a dirty bit per 4 KB page.
- **The control state**: one trivially copyable structure with everything else the chip remembers - power and clock, the SPI transaction in progress, scan position, the graphics context, bitmap handles, the coprocessor's position inside its current command, the sound engine, the last frame's metrics.
- **Derived data**: caches the library rebuilds from the two above whenever it needs to - decode tables, the recorded walk of the display list, which lines can be kept, palettes in use. None of it is saved.

That split is what makes snapshots simple: the control state plus the regions is the whole chip ([§6](#6-state)).

## 2. Time

The chip has one clock, the system clock. `EveAdvance(clocks)` moves it forward in steps that end at the next event: a line coming due, the end of a frame, a coprocessor step whose cost has elapsed, the sample on which a sound effect or a playback ends. Each step advances, in order, the scan, the audio engine and the coprocessor. `EveClocksToNextEvent` reports the length of the next step, so a host can skip to it.

The scan counts pixel clocks over `REG_HCYCLE` × `REG_VCYCLE` (pixel clock = system clock / `REG_PCLK`). The frame event - `REG_FRAMES` increments, a pending `DLSWAP_FRAME` swap happens, `INT_SWAP` rises, the host's completed-frame count increases - happens at the end of the last visible line. `REG_PCLK` = 0 stops the scan; `REG_CLOCK` keeps counting.

## 3. Drawing

### 3.1 Line by line, in step with the beam

The FT812 has no frame buffer: it runs the display list again for every line, a line ahead of the scan, into a line buffer. unreal-eve does the same. For each visible line the active display list runs from its start; every primitive is asked only for its span on that line; the span's pixels go through the per-pixel pipeline into the line's color, stencil and tag buffers; the output stage writes the finished line into the host's frame buffer.

Lines are drawn when they come due, but lazily: the library counts the lines whose time has come and draws them just before anything they read can change - a host or coprocessor write to `RAM_G` or the display list, a register the drawing reads, the end of the frame, an `EveSetOutput` call. Memory does not change between those points, so every line sees exactly what it would have seen at its own moment on the hardware: a program that rewrites a palette or a bitmap in the middle of the picture gets the same split picture.

Each line's cost - display list commands executed plus fill clocks per primitive and bitmap format - is counted against the clocks the chip has for a line (`REG_HCYCLE` × `REG_PCLK`). The per-line costs and the frame's summary are what `EveGetLineCost` and `EveGetFrameMetrics` report.

### 3.2 The primitives

- **Points, lines and rectangles** are antialiased with a coverage table measured on the chip: by radius and by the pixel's distance to the shape's core, in 1/16 pixel. Pixels are sampled at integer positions, as the chip does.
- **Edge strips** are not antialiased; each fills one span per line, its edge at whole pixels.
- **Bitmaps** support every FT812 format (`ARGB1555` ... `PALETTED8`, `L2`, `TEXT8X8`, `TEXTVGA`, `BARGRAPH`), cells, the 8.8 / 15.8 transform, `NEAREST` and `BILINEAR` (sampled at x' itself, no half-texel offset), `BORDER` and `REPEAT`.
- The **per-pixel pipeline** applies scissor, alpha test, stencil test and update, blend (the six factors, products rounded as `(a × b + 127) / 255`), color mask and tag, in the chip's order.

### 3.3 The output stage

The finished line goes through `REG_SWIZZLE` (which source channel drives each color pin), `REG_CSPREAD` (red one clock early, blue one clock late) and `REG_ROTATE` (all eight orientations; the portrait ones draw the whole logical picture when the frame's first line is due, then write it transposed) into the host's ARGB8888 buffer.

### 3.4 Fast paths

The general path does everything per pixel. Fast paths take the common cases in tight loops and SIMD kernels: axis-aligned bitmap transforms (scaling, mirroring) with table-driven decoding per format, `REPEAT` wrapping, palettes, filled spans of shapes, the default blend and the usual masking blends, the output conversion. Each one gives the same bytes as the general path it replaces; the general path stays as the reference.

Two more savings avoid work altogether:

- **The walk of the display list is recorded once per frame**: which commands reach which lines, with their graphics context. Later lines replay the recording instead of interpreting the list again, as long as nothing the walk depends on changed.
- **Unchanged lines are kept.** A line whose display list steps, `RAM_G` pages read and drawing registers are the same as when it was last drawn has the same pixels and cost; it is left as it is in the frame buffer. This is why the host treats the buffer as read-only ([usage.md §5](usage.md#5-the-picture)).

The SIMD kernels (NEON on ARM, SSE2 on x86) have a plain C++ twin with the same results; `EVE_SIMD=OFF` builds only the twins. The library is built with `-ffp-contract=off` (no fused multiply-add) so that the few floating-point steps give the same result on every compiler and CPU.

## 4. The coprocessor

The coprocessor is a state machine over the command ring. At each step it plans the next piece of work - copy one display list word, start a command and read its parameters, or advance the command in flight by one piece - together with the piece's cost in system clocks; when the cost has elapsed, it applies the piece. It never reads past `REG_CMD_WRITE`: a command whose data has not arrived waits (`EVE_COPRO_WAITING_DATA`), as does `CMD_DLSTART` behind a pending swap.

| Kind | Commands | How |
|---|---|---|
| Display list | words in the ring, `CMD_DLSTART`, `CMD_SWAP`, `CMD_APPEND` | copied to `RAM_DL` at `REG_CMD_DL` |
| Memory | `CMD_MEMWRITE`, `MEMSET`, `MEMZERO`, `MEMCPY`, `MEMCRC`, `REGREAD`, `GETPTR`, `INFLATE` | progress kept in the coprocessor's record; `INFLATE` streams through the inflater, its state or consumed input in `INFLIGHT` |
| Matrix | `CMD_LOADIDENTITY`, `TRANSLATE`, `SCALE`, `ROTATE`, `SETMATRIX`, `GETMATRIX` | the current matrix is kept as the bitmap transform itself (screen to bitmap); angle steps and rounding as the coprocessor ROM does them |
| Text | `CMD_TEXT`, `NUMBER`, `SETFONT`, `SETFONT2`, `ROMFONT`, `SETBITMAP`, `GRADIENT`, `SETBASE` | the display list words are generated whole into `INFLIGHT`, in the order the ROM emits them, then copied as their cost elapses |
| Widgets | `CMD_BUTTON`, `KEYS`, `PROGRESS`, `SLIDER`, `SCROLLBAR`, `TOGGLE`, `DIAL`, `GAUGE`, `CLOCK` | generated and emitted like text, word for word as the chip's firmware does |
| Animations | `CMD_SPINNER`, `SCREENSAVER`, `SKETCH`, `CSKETCH`, `STOP` | the command writes its display list, then a background step moves it on each frame (or touch) until `CMD_STOP` |
| Logo | `CMD_LOGO` | its pictures are inflated from ROM to `RAM_G`, then 128 lists are drawn, each after the swap of the one before |
| Snapshots | `CMD_SNAPSHOT`, `SNAPSHOT2` | the display list is drawn into `RAM_G`, dithered in the 16-bit formats |
| Media | `CMD_LOADIMAGE`, `MEDIAFIFO`, `PLAYVIDEO`, `VIDEOSTART`, `VIDEOFRAME` | the file is collected into `INFLIGHT` (from the ring or the media FIFO), checked against the chip's limits, decoded, converted into `RAM_G`, then the bitmap's display list words are emitted |

Invalid data, an unknown command code, a display list overflow and the commands the library does not emulate fault the coprocessor: `REG_CMD_READ` reads `0xFFF` until the host's recovery sequence (`REG_CPURESET`, the ring pointers), as on the chip. `EveGetCoprocessor` shows the fault's reason.

Command durations are not documented. By default they are 0: the coprocessor runs everything in the ring at once, which is what software that waits for `REG_CMD_READ` = `REG_CMD_WRITE` expects. With firmware timing (`EveSetCoprocessorTiming`) each piece takes the clocks the chip's firmware spends on it. For most commands that is a count over their parameters (`eve-copro-timing`); for compressed data it follows the data, so clock models walk the stream as the firmware does (`eve-copro-inflate`, `-png`, `-jpeg`, `-video`). The coprocessor applies a step at once and holds back what the host sees (`REG_CMD_READ`, `REG_CMDB_SPACE`, `INT_CMDEMPTY`) until the step's clocks have passed. Between commands, and while a command waits for the rest of its words, the firmware goes round a loop that looks at `REG_CMD_WRITE` at fixed points and runs the background work (animations, trackers, the timer) each round; the library keeps that loop's phase, so a word is taken at the look that would see it on the chip.

## 5. Decoders

Decoding is behind the interfaces of `eve/decoders.h`. The library applies the chip's rules itself - file structure, sizes, formats, the bitmap layout it will write - and a decoder only turns bytes into pixels. The built-in decoders are vendored, compiled into the library's own namespace (`tinfl` renamed, `stb_image` with internal linkage), and can be replaced one by one.

## 6. State

`EveSaveState` copies the control state; the host copies the regions. Because every long operation keeps its progress in the control state and its working memory in `INFLIGHT`, a snapshot can be taken between any two `EveAdvance` or bus calls - in the middle of an image being decoded, a stream being inflated, a line of text being emitted - and resumes from the same point. After `EveMemoryRestored` and `EveLoadState` the derived data is invalidated and rebuilt on demand; the next frame is drawn in full.

The control state is versioned and records the chip model; `EveLoadState` refuses a block of another version, size or model.

## 7. What the library does not do

- No threads by default: everything runs inside the host's calls, on the host's thread. Only the drawing can be moved off it, on request (`EveSetAsyncDrawing`, `EveSetDrawThreads`); timing, the coprocessor and the registers always stay on the host's thread.
- Memory: the regions and line buffers are allocated when the chip is created; the drawing caches grow to the size a display list needs in its first frames and then stay.
- No host knowledge: the library does not know which machine it is in. Clock rates, the ROM, decoders and the frame buffer come from the host.
- Sound: one output sample per 1/48 000 s of chip time; while nothing plays and the host does not take the output, the engine only moves its time.
