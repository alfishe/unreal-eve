// unreal-eve - behaviour the FT812 documents leave open.
//
// Every point the datasheet and the programming guide do not settle, and that can be a
// number or a switch, is one named constant here with the choice made and why. Values
// that were observed on the chip's behaviour say so. No guess is hidden inside an
// expression elsewhere in the library.
#pragma once

#include <cstdint>

namespace EveLib
{

// --- Address space and host interface --------------------------------------------------

// Reads of reserved addresses return this value; writes are ignored. Not settled by the
// documents; zero is the neutral choice.
constexpr uint8_t kReservedReadValue = 0x00;
// A writable register keeps all 32 bits written and reads them back; the chip uses only
// its own bits (observed: masked registers read back what was written).
constexpr bool kRegistersKeepAllBits = true;
// MISO while the host clocks address and dummy bytes. Not settled by the documents; an
// undriven line reads high.
constexpr uint8_t kMisoUndefinedValue = 0xFF;
// Transactions with prefix 11 are ignored.
// A partial word left in REG_CMDB_WRITE at CS_N high is dropped: the FIFO takes whole
// words only.
constexpr bool kCmdbDropPartialWord = true;
// REG_SPI_WIDTH bit 2 (an extra dummy byte on reads) is honoured, as the datasheet says.
constexpr bool kSpiWidthExtraDummy = true;
// Memory transactions are served only in the ACTIVE power state.
constexpr bool kMemoryAccessOnlyWhenActive = true;
// System clocks from a reset (ACTIVE after power-on, RST_PULSE, clock switch) until
// REG_ID reads 0x7C. The programming guide allows up to 300 ms; 0 works for software
// that polls REG_ID, as boot code does.
constexpr uint64_t kIdReadyDelayClocks = 0;
// RST_PULSE keeps RAM_G (and re-writes the chip ID); PWRDOWN loses it.
constexpr bool kRstPulseClearsRamG = false;
// System clock multiplier when CLKSEL selected 0 (datasheet: 5 x input).
constexpr uint32_t kDefaultClockMultiplier = 5;
// Internal oscillator frequency.
constexpr uint32_t kInternalOscillatorHz = 12000000;
// CLKSEL multipliers outside this range are ignored. The datasheet allows 2...5, but
// boards run the chip at 6...10, so the upper bound is the field's own limit.
constexpr uint32_t kMinClockMultiplier = 2;
constexpr uint32_t kMaxClockMultiplier = 63;

// --- Registers -------------------------------------------------------------------------

// REG_CPURESET reset value: 0 in the programming guide, 2 in the datasheet. The SDK boot
// code waits for 0.
constexpr uint32_t kCpuResetResetValue = 0;
// REG_GPIOX reset value: 0x8000 in the programming guide, 0x0080 in the datasheet;
// observed: 0, as REG_GPIO_DIR and REG_GPIOX_DIR.
constexpr uint32_t kGpioxResetValue = 0;
// REG_FREQUENCY width: 28 bits in the datasheet, 32 in the programming guide; all 32 kept.
constexpr uint32_t kFrequencyMask = 0xFFFFFFFF;
// REG_ADAPTIVE_FRAMERATE reset value (observed: 0).
constexpr uint32_t kAdaptiveFramerateResetValue = 0;
// REG_DATESTAMP contents (16 bytes): a build string of the chip's firmware, not
// documented; read as zeros.
constexpr uint8_t kDatestampByte = 0x00;
// A register's side effect runs when its last byte (offset 3) is written or when the
// transaction ends, whichever comes first.
// A write of 3 to REG_DLSWAP stays in the register and swaps nothing (observed); a write
// of 0 leaves a pending swap as it is (not settled by the documents).
constexpr bool kDlswapIgnoreZeroAndThree = true;
// REG_CLOCK keeps running while REG_PCLK = 0: it counts system clocks, which still run.
constexpr bool kClockRunsWithoutPclk = true;

// --- Scan and swap ---------------------------------------------------------------------

// How many lines ahead of the scan a line is drawn. Not settled by the documents; one
// line, as a line buffer implies.
constexpr uint32_t kLineLookahead = 1;
// The frame event (REG_FRAMES, DLSWAP_FRAME, INT_SWAP, completed frame) happens at the
// end of the last visible line (true) or of the last line of the frame. Not settled by
// the documents; the end of the picture gives software the whole blanking time.
constexpr bool kFrameEventAtEndOfVisible = true;
// A swap copies the pending list into the active one (true) or exchanges the two
// (false). Observed: exchange - after a swap RAM_DL reads the list that was active before.
constexpr bool kSwapCopiesList = false;

// --- Display list ----------------------------------------------------------------------

// When the graphics context is reset. Observed: per line (a COLOR_RGB after a rectangle
// does not colour it on later lines).
enum class ContextReset { PerLine, PerFrame, Never };
constexpr ContextReset kContextReset = ContextReset::PerLine;
// Clocks of the line period not available to drawing. Not settled by the documents;
// practice suggests about 44 at HCYCLE 1344, kept at 0 until measured on the chip.
constexpr uint32_t kLineBudgetOverhead = 0;
// Line budget metrics: the soft budget's default margin below the hard budget, percent
// (practice: keep about 10 % below the theoretical 1344 clocks per line).
constexpr uint32_t kLineBudgetMarginPercent = 10;
// The line budget floor, applied when HCYCLE x PCLK >= this value (programming guide).
constexpr uint32_t kLineBudgetFloor = 2048;
// Fill cost of points, lines, rectangles and edge strips, pixels per clock. Not settled
// by the documents.
constexpr uint32_t kPrimitivePixelsPerClock = 16;
// BILINEAR samples at x' itself (no half-texel offset); with the weights and rounding of
// eve-bitmap.cpp this matches the chip's filtered pictures exactly.
constexpr int32_t kBilinearOffset = 0;
// Bilinear fill rates from the programming guide's table (its text says 1/4).
constexpr uint32_t kBilinearPixelsPerClock = 4;
constexpr uint32_t kBilinearPalettedPixelsPerClock = 2;
// Running off the end of RAM_DL without DISPLAY ends the list.
// Unknown opcodes are executed as NOP.
// The graphics engine's bitmap parameters of handles 16...31 are set to the ROM fonts at
// reset (true) or only when the coprocessor draws text. Not settled by the documents; at
// reset lets a display list use the ROM fonts directly.
constexpr bool kRomFontHandlesAtReset = true;
// After reset the handles from this one on are BILINEAR (observed when they are scaled);
// CMD_ROMFONT makes a handle NEAREST. Not settled by the documents.
constexpr uint32_t kFirstBilinearFontAtReset = 25;
// SCISSOR_SIZE initial value 2048 x 2048 (programming guide; its context table says HSIZE).
constexpr uint32_t kScissorInitialSize = 2048;
// A list that loops (JUMP back) is cut after this many commands on one line; the
// hardware runs out of line time long before.
constexpr uint32_t kMaxCommandsPerLine = 8 * 2048;

// --- Pixels ----------------------------------------------------------------------------

// Where a pixel is sampled, offset in 1/16 pixel from its corner. Observed: at the
// integer position (profiles of lines, rectangles and points are symmetric about integer
// coordinates).
constexpr int32_t kPixelCenter = 0;
// Antialiased points, lines and rectangles: the coverage table of eve-aa-table.cpp, by
// radius and distance.
// Edge strips: see DrawEdge.
// Expansion of n-bit channels to 8 bits by bit replication (L4 x -> x * 17, 5-bit
// x -> (x << 3) | (x >> 2)); false = shift left only. Not settled by the documents;
// replication gives full white.
constexpr bool kExpandByReplication = true;
// Product of two 8-bit values (colour modulation, blend factors):
// true = (a x b + 127) / 255, false = (a x (b + 1)) >> 8. Not settled by the documents.
constexpr bool kMultiplyRoundDiv255 = true;
// The tag buffer where a line's list neither clears nor draws it (observed).
constexpr uint8_t kTagAtLineStart = 255;
// REG_TAG_X / Y are the screen's when REG_ROTATE swaps the axes (observed).
constexpr bool kTagPointRotates = true;
// INCR past 255 and DECR below 0 wrap round (observed); the programming guide refers to
// OpenGL's definition, where they stop.
constexpr bool kStencilCountWraps = true;
// Stencil ops 6 and 7 (INCR_WRAP / DECR_WRAP in some SDK headers) keep the value
// (observed).
constexpr bool kStencilWrapOps = false;
// BITMAP_SIZE / BITMAP_LAYOUT leave the _H high bits as they are. Not settled by the
// documents.
constexpr bool kSizeKeepsHighBits = true;
// TEXTVGA draws a set glyph pixel in the VGA colour of the attribute's low nibble, the
// rest transparent (observed behaviour).
// REG_ROTATE: a portrait orientation draws the whole logical picture when the frame's
// first line is due (not line by line).
// REG_CSPREAD = 1 at line edges: a pixel without a neighbour keeps its own red / blue.
// Not settled by the documents.
constexpr bool kCspreadEdgeKeepsOwn = true;

// --- Coprocessor -----------------------------------------------------------------------

// Coprocessor costs in system clocks. Not documented; all 0 = instant execution.
constexpr uint32_t kCostCommand = 0;
constexpr uint32_t kCostDisplayListWord = 0;
constexpr uint32_t kCostMemoryPerByte = 0;  // MEMCPY, MEMSET, MEMZERO, MEMWRITE, APPEND
constexpr uint32_t kCostMemcrcPerByte = 0;
constexpr uint32_t kCostInflatePerOutputByte = 0;
constexpr uint32_t kCostLoadImagePerPixel = 0;
// The coprocessor matrix is kept as the bitmap transform (screen -> bitmap);
// CMD_SETMATRIX converts 16.16 to 8.8 / 15.8 by rounding down (observed: rotating by
// 45 degrees gives D = -182).
constexpr bool kMatrixRoundToNearest = false;
// CMD_LOADIMAGE limits reported for real boards: larger images fault.
constexpr uint32_t kJpegMaxPixels = 524288;
constexpr uint32_t kPngMaxPixels = 483328;
constexpr uint32_t kImageMaxWidth = 1024;
constexpr uint32_t kImageMaxHeight = 768;
// 8-bit channels to RGB565 / ARGB4 by truncation (false: rounding). Not settled by the
// documents.
constexpr bool kLoadImageTruncates = true;
// REG_CMD_DL after fault recovery is left unchanged.
constexpr bool kRecoveryKeepsCmdDl = true;
// CMD_INFLATE expects a zlib stream with its 2-byte header.
constexpr bool kInflateZlibHeader = true;
// CMD_MEMCPY copies forward, byte by byte.
// CMD_MEDIAFIFO sets READ = WRITE = ptr.

// --- Touch engine ---------------------------------------------------------------------

// Taken from the datasheet; not yet checked on a real chip.
// REG_TOUCH_MODE 3 (continuous, about 1000 readings a second): the ideal panel is read
// whenever the host's touch changes and at every frame, not on a 1 ms grid.
constexpr bool kTouchContinuousOnChange = true;
// REG_TOUCH_MODE 1 (one-shot): the reading comes at once when 1 is written, not after the
// conversion time (REG_TOUCH_CHARGE, REG_TOUCH_SETTLE, REG_TOUCH_OVERSAMPLE).
constexpr bool kTouchOneShotAtOnce = true;
// REG_TOUCH_RZTHRESH: a touch is accepted when REG_TOUCH_RZ <= the threshold (lower is
// more pressure); a lighter one reads as no touch.
constexpr bool kTouchThresholdInclusive = true;
// INT_TOUCH: raised when the panel is pressed (in every REG_TOUCH_MODE, at any pressure),
// not at each reading while it stays pressed.
constexpr bool kTouchInterruptOnPress = true;
// REG_TOUCH_DIRECT_XY: the panel's ADC reading, the ideal panel's pixel in 10 bits (bit 31
// set while not pressed); REG_TOUCH_DIRECT_Z1Z2 stays 0 (how REG_TOUCH_RZ comes from Z1 and
// Z2 is not documented).
constexpr bool kTouchDirectXyFromPixel = true;
// Datasheet: in STANDBY and SLEEP (not PWRDOWN) a touch of the resistive panel holds INT_N
// low, whatever the interrupt registers say; the engine takes no readings then (its clock is
// gated) and sets no flags, so a press that began asleep raises no INT_TOUCH (not yet checked
// on a real chip).
constexpr bool kTouchWakesHostAsleep = true;

// --- Pins ------------------------------------------------------------------------------

// REG_GPIO (legacy) bits 0, 1, 7 and REG_GPIOX bits 0, 1, 15 are the same pins (GPIO0, GPIO1,
// DISP), and so for the _DIR registers: a write to one shows in the other. Not yet checked on
// a real chip.
constexpr bool kGpioLegacyAliasesGpiox = true;

// --- State -----------------------------------------------------------------------------

// Capacity of the INFLIGHT state region: the largest image file the chip accepts plus the
// inflate decoder state.
constexpr uint32_t kInflightCapacity = 1024 * 1024 + 64 * 1024;

} // namespace EveLib
