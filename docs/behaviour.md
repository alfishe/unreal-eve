# What is emulated

The FT812 as the FT81x datasheet and programming guide describe it, and as the chip behaves where they are silent or contradict each other. This page lists what the library covers, what it leaves out, and every choice it makes where the documents do not settle the behaviour. Each such choice is one named constant in [`src/eve-tunables.h`](../src/eve-tunables.h); nothing else in the library guesses.

## Covered

| Part | What |
|---|---|
| Host bus | SPI framing: one dummy byte on reads, two with `REG_SPI_WIDTH` bit 2; auto-increment; the `RAM_CMD` write wrap; `REG_CMDB_WRITE` / `REG_CMDB_SPACE`; host commands and power states (`ACTIVE`, `STANDBY`, `SLEEP`, `PWRDOWN`), `CLKEXT` / `CLKINT` / `CLKSEL`, `RST_PULSE` |
| Registers | the FT812 register table: reset values, widths, read-only and clear-on-read registers, computed registers (`REG_ID`, `REG_CLOCK`, `REG_FRAMES`, `REG_CMDB_SPACE`, ...) |
| Timing | scan timing in system clocks, frame events, frame and line swaps (`REG_DLSWAP`), `INT_N` and every interrupt source; `REG_RENDERMODE` 1 (no frames while it is set; `REG_SNAPSHOT` puts line `REG_SNAPY` into `RAM_SCREENSHOT` at `0x3C2000` in `REG_SNAPFORMAT`: ARGB4 and RGB565 dithered as `CMD_SNAPSHOT2`, otherwise ARGB8) |
| Sound | the output, sample for sample, at 48 kHz: every `REG_SOUND` effect (waves, pips, DTMF, the instruments and their notes, the percussion, mute / unmute, the 1 kHz tone; their data from the ROM image) with `REG_VOL_SOUND`; sample playback (linear, u-law, IMA ADPCM; resampled from 8 to 48 kHz) with `REG_VOL_PB`; `REG_PLAY`, `REG_PLAYBACK_PLAY`, `REG_PLAYBACK_READPTR`, `INT_SOUND`, `INT_PLAYBACK` on the sample that changes them. The host reads the samples with `EveReadAudio` ([usage](usage.md#6-interrupts-touch-and-sound)) |
| Graphics engine | every FT81x display list command; call stack, macros, context stack; all primitives; all FT812 bitmap formats; `NEAREST` / `BILINEAR`, `BORDER` / `REPEAT`, cells, palettes; scissor, alpha test, stencil, blend, color mask, tag and `REG_TAG`; line cost and budget; `REG_ROTATE` (all eight), `REG_SWIZZLE`, `REG_CSPREAD` |
| Coprocessor | the ring with faults and recovery; memory commands; `CMD_INFLATE`; matrices; `CMD_TEXT`, `CMD_NUMBER`, fonts (`SETFONT`, `SETFONT2`, `ROMFONT`), `CMD_SETBITMAP`, `CMD_GRADIENT`; the widgets (`CMD_BUTTON`, `CMD_KEYS`, `CMD_PROGRESS`, `CMD_SLIDER`, `CMD_SCROLLBAR`, `CMD_TOGGLE`, `CMD_DIAL`, `CMD_GAUGE`, `CMD_CLOCK`), `CMD_SPINNER`, `CMD_SCREENSAVER`, `CMD_LOGO` (all 128 lists; it ends with `REG_CMD_READ` and `REG_CMD_WRITE` at 0, words written meanwhile are lost), `CMD_SKETCH`, `CMD_CSKETCH`, `CMD_STOP`, `CMD_TRACK`, `CMD_CALIBRATE`, `CMD_TOUCH_TRANSFORM` (the transform worked out as the firmware does, its rounding included), `CMD_SNAPSHOT`, `CMD_SNAPSHOT2`, `CMD_INTERRUPT`, each with the display list words the chip's firmware writes; the media FIFO; `CMD_LOADIMAGE` (PNG, baseline JPEG decoded as the chip's JPEG block does, the chip's limits and output formats, `OPT_FULLSCREEN`); `CMD_PLAYVIDEO`, `CMD_VIDEOSTART`, `CMD_VIDEOFRAME` (M-JPEG AVI); the undocumented command codes as the coprocessor ROM runs them (most complete without effect, a few hang, some fault) |
| Coprocessor timing | instant by default; `EveSetCoprocessorTiming` makes every command take the clocks the chip's firmware spends on it, to the clock: `REG_CMD_READ` (and `REG_MEDIAFIFO_READ`) move when the firmware moves them; the wake from idle at the phase of the idle loop; commands whose parameters or data come in pieces; the background work between commands (animations, trackers, the `CMD_INTERRUPT` timer); `REG_CLOCK` as `CMD_SKETCH` reads it. Not counted: the JPEG block's own decoding time and `OPT_NOTEAR`'s wait for the scan (see [usage](usage.md#4-time)) |
| Touch | a resistive panel, an ideal one, pressed by the host (`EveSetTouch` / `EveReleaseTouch`): `REG_TOUCH_RAW_XY`, `REG_TOUCH_RZ`, `REG_TOUCH_SCREEN_XY` through `REG_TOUCH_TRANSFORM_A` ... `F`, `REG_TOUCH_TAG_XY` and `REG_TOUCH_TAG` looked up as the scan draws the point's line, `REG_ROTATE` included; `CMD_SETROTATE` turns the transform as the firmware does; the trackers (`REG_TRACKER` ... `REG_TRACKER_4`) and their cost in the firmware's loops; `CMD_CALIBRATE` and `CMD_TOUCH_TRANSFORM` with firmware timing follow the firmware's reads clock by clock; `REG_TOUCH_MODE`, `REG_TOUCH_RZTHRESH`, `REG_TOUCH_DIRECT_XY`, `INT_TOUCH`, `INT_TAG`, `INT_CONVCOMPLETE` as the datasheet says; in `STANDBY` and `SLEEP` a press holds INT_N low (not yet checked on a real chip) |
| Pins | GPIO0 ... GPIO3 and DISP (`REG_GPIO`, `REG_GPIOX` and their _DIR registers, the legacy ones the same pins) and the backlight (`REG_PWM_DUTY`, `REG_PWM_HZ`), reported to the host with `EveGetPins`; input levels from `EveSetPinInputs` |
| State | snapshots at any point, operations in flight included |

## Not covered

| Part | What happens |
|---|---|
| Other EVE chips | FT80x, FT810 / 811 / 813 and BT81x are not emulated (`EVE_MODEL_FT812` is the only model) |
| Touch | the panel is ideal: the conversion settings (`REG_TOUCH_CHARGE`, `REG_TOUCH_SETTLE`, `REG_TOUCH_OVERSAMPLE`, `REG_TOUCH_ADC_MODE`) change nothing, mode 3 reads at each change and each frame rather than 1000 times a second, `REG_TOUCH_DIRECT_Z1Z2` stays 0 |
| Others | `REG_TAP_CRC` reads 0 (its CRC is not documented) |

## Choices where the documents are silent

"Observed" means the value follows how the chip behaves; the others are choices, made as described.

### Host interface

| Point | Choice |
|---|---|
| Reads of reserved addresses | 0; writes ignored |
| A register's unused bits | kept as written and read back (observed); the chip uses only its own bits |
| MISO during address and dummy bytes | `0xFF` |
| A partial word left in `REG_CMDB_WRITE` at `CS_N` high | dropped |
| Memory access outside `ACTIVE` | ignored |
| Time from a reset until `REG_ID` reads `0x7C` | 0 clocks (the guide allows up to 300 ms; boot code polls) |
| `RST_PULSE` | keeps `RAM_G`; `PWRDOWN` loses it |
| `CLKSEL` multiplier range | 2 to 63 (the datasheet says 2 to 5; boards run the chip at 6 to 10) |

### Registers

| Point | Choice |
|---|---|
| `REG_CPURESET` reset value | 0 (programming guide; the datasheet says 2) |
| `REG_GPIOX` reset value | 0 (observed; the documents say `0x8000` and `0x0080`) |
| `REG_FREQUENCY` width | 32 bits |
| `REG_DATESTAMP` | zeros |
| `REG_DLSWAP` written with 3 | stays, swaps nothing (observed); 0 leaves a pending swap |
| `REG_CLOCK` with `REG_PCLK` = 0 | keeps counting |

### Scan and display list

| Point | Choice |
|---|---|
| How far ahead of the scan a line is drawn | one line |
| Frame event | at the end of the last visible line |
| Swap | exchanges the two lists (observed: after a swap `RAM_DL` reads the list that was active) |
| Graphics context reset | every line (observed) |
| Line budget overhead | 0 clocks of the line period kept from drawing; the budget is `REG_HCYCLE` × `REG_PCLK`, with the guide's floor at 2048 |
| Fill rates | 16 pixels per clock for points, lines, rectangles and edge strips; bilinear 4, bilinear paletted 2 (the guide's table) |
| Handles 16 to 31 at reset | set to the ROM fonts, so a display list can use them directly; 25 to 31 are `BILINEAR` (observed) |
| `SCISSOR_SIZE` at reset | 2048 × 2048 |
| A list without `DISPLAY` | ends at the end of `RAM_DL`; unknown opcodes run as `NOP`; a list that loops is cut after 16 384 commands on a line |

### Pixels

| Point | Choice |
|---|---|
| Where a pixel is sampled | at its integer position (observed) |
| Antialiasing of points, lines, rectangles | a measured coverage table; the foot of a pixel's perpendicular on a line is found in the chip's own short-mantissa arithmetic, so slanted lines' soft edges come out as on the chip (observed) |
| Edge strips | not antialiased; one span per line; a slanted edge's x in the same arithmetic as lines (observed) |
| `BILINEAR` | samples at x' itself, no half-texel offset (observed) |
| Widening n-bit channels | bit replication (L4 x → 17x), so full white stays full white |
| 8-bit products (color, blend) | `(a × b + 127) / 255` |
| Stencil `INCR` / `DECR` | wrap round: 255 + 1 = 0 (observed); the guide refers to OpenGL's definition, where they stop |
| Stencil operations 6 and 7 | keep the value (observed) |
| `REPEAT` | masks the coordinate with side − 1 (observed); the guide asks for sides that are powers of two |
| `TEXT8X8`, `TEXTVGA` layout height | in rows of characters (observed) |
| `BARGRAPH` | has neither top nor bottom, whatever its layout's height (observed) |
| Tag buffer | a line starts at 255: what `REG_TAG` reads where a list writes no tag (observed) |
| `REG_TAG_X` / `REG_TAG_Y` in portrait | swapped with the axes (observed) |
| `BITMAP_SIZE` / `BITMAP_LAYOUT` | leave the `_H` high bits as they are |
| `REG_CSPREAD` at line edges | a pixel without a neighbour keeps its own red / blue |

### Coprocessor

| Point | Choice |
|---|---|
| Command durations | all 0 by default: the ring runs at once. With `EVE_COPRO_TIMING_FIRMWARE`, one firmware instruction per system clock; the JPEG block's own time is taken as none |
| `CMD_SETMATRIX` rounding | down (observed: 45° gives D = −182) |
| `CMD_LOADIMAGE` limits | JPEG up to 524 288 pixels, PNG up to 483 328 pixels, 1024 × 768 at most; larger images fault |
| `CMD_LOADIMAGE` color conversion | truncation to RGB565 / ARGB4 |
| `OPT_FULLSCREEN` | scales by min(screen / image) per side, bilinear (observed) |
| `CMD_PLAYVIDEO` | each frame decoded to `RAM_G` 0, one display list for all of them; the pace is the video's rate in display frames, by `REG_FREQUENCY` (observed) |
| `OPT_NOTEAR` | waits for the next frame |
| `CMD_MEMCRC` | CRC-32 as zlib computes it |
| `REG_CMD_DL` after fault recovery | unchanged |
| `REG_CMD_DL` written by the host | any value; a display list word at an unaligned one faults with nothing stored; after the word at 0x1FFC it stays at 0x1FFF (observed) |
| `CMD_APPEND` | adds its length to `REG_CMD_DL` first (13 bits, wrapping), then copies that many bytes, any length and alignment, to where the list was (observed) |
| Negative pointer (bit 31) of `CMD_INFLATE` / `CMD_LOADIMAGE` | the end of the last inflate / the last image written; `CMD_COLDSTART` clears both (observed) |
| `CMD_INFLATE` input | a zlib stream with its 2-byte header |
| JPEG without a scan | `CMD_LOADIMAGE` and the video commands end with no image and no display list words (observed) |
| JPEG without SOF0 | decoded with the width and height left in the JPEG block's registers by the last image (observed) |
| JPEG `DQT` / `DHT` shorter than their tables | read on past the segment, as the chip does (observed) |
| `CMD_PLAYVIDEO` / `CMD_VIDEOFRAME` with firmware timing | start before all their parameters are in the ring; `CMD_VIDEOFRAME` waits for its pointer word later (observed) |
| `CMD_SKETCH` / `CMD_CSKETCH` line with firmware timing | the drawing's time counted per step; the rate sizes the step from `REG_CLOCK` as the chip reads it (observed) |
| Wake from idle with firmware timing | depends on which look of the idle loop sees the new words: 11 and 19 clocks after a command's end, then after 63 and the hook, then every 36 and the hook (observed) |
| A parameter or `CMD_MEMWRITE` data word that comes late, with firmware timing | seen at the next look of a wait loop like the idle one; the first `CMD_TRACK` clears the tracker table before it reads its parameters (observed) |
| `CMD_DLSTART` waiting for a swap, with firmware timing | looks 44 clocks after its start, then every 29 and the hook; goes on 43 clocks after the look that sees the swap done. `CMD_SWAP` writes `REG_DLSWAP` 8 clocks before its end (observed) |
| `CMD_SNAPSHOT2` with the scan running, with firmware timing | waits on the scan for 46 clocks before it reads its parameters and restores `REG_PCLK` / `REG_VCYCLE` in 10 more at its end (observed) |
| `CMD_INTERRUPT` timer with firmware timing | `INT_CMDFLAG` comes when a loop's look at `REG_CLOCK` sees the timer due: the idle loop's some clocks after its look at `REG_CMD_WRITE`, the wait loops' each round (observed) |
| Faults with firmware timing | at the firmware's clock: a command whose first display list word cannot be stored faults at that store, before the parameters it reads after it; a list word stored later faults 55 clocks into it; `CMD_LOADIMAGE` of a file neither PNG nor JPEG faults 78 clocks after its first word (observed) |
| List stores before a wait for a parameter, with firmware timing | the words a command stores before its next parameter comes take their clocks before the wait, 14 a word with `REG_CMD_DL` at 0x1000 and up (observed) |
| `CMD_INFLATE` / `CMD_LOADIMAGE` data that comes late, with firmware timing | seen at the next look of the command's wait loop: the inflate, the PNG and a JPEG's marker segments in a loop with the idle loop's looks (the first where the work before the data is done), a JPEG's scan in one that looks once a round of 36 clocks and the hook; from the media FIFO a look every 17 clocks (30 and the hook in a JPEG's scan); a negative pointer's end is taken as `CMD_LOADIMAGE` reads the pointer, before it waits for its options (observed) |
| JPEG scan words, with firmware timing | 8 words when the ring (or the media FIFO, up to its end) holds 32 bytes or more at the word loop's data check (from the FIFO 8 clocks after it), else one; words written up to that clock count; the same in the video commands (observed) |

### Audio

| Point | Choice |
|---|---|
| `REG_PLAY` while an effect plays | reads 0xFF; 0 when it has ended (observed) |
| Which effects end by themselves | pips, the instruments, the percussion, mute and unmute; the waves (0x00 ... 0x0F, silence 0x00 included), DTMF and 0xF0 play until the next trigger (observed) |
| A new trigger while an effect plays | the effect fades out within the sample, then the new one starts; `INT_SOUND` for the one that ended |
| `REG_PLAYBACK_FREQ` outside 8000 ... 48000 | one data sample per output sample, as at 48000 (observed) |
| u-law decoding | 0x7F reads -1 and 0xFF reads 0 (observed) |
| `REG_PLAYBACK_PLAY` 0 while playing | stops at once, no `INT_PLAYBACK` |
