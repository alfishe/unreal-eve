// unreal-eve examples - the FT812 as host software sees it: memory map, registers, host
// commands, display list words and coprocessor commands, named as in the FT81x datasheet
// and programming guide. The library itself needs none of this; a host program does.
#pragma once

#include <cstdint>

namespace ft812
{

// --- Memory map ------------------------------------------------------------------------

constexpr uint32_t RAM_G = 0x000000;       // 1 MB of graphics memory
constexpr uint32_t RAM_G_SIZE = 1024 * 1024;
constexpr uint32_t ROM_FONT = 0x1E0000;    // ROM fonts (from the host's ROM image)
constexpr uint32_t ROM_FONTROOT = 0x2FFFFC; // address of the ROM font table
constexpr uint32_t RAM_DL = 0x300000;      // 8 KB display list, 2048 words
constexpr uint32_t RAM_DL_WORDS = 2048;
constexpr uint32_t RAM_REG = 0x302000;     // registers
constexpr uint32_t RAM_CMD = 0x308000;     // 4 KB coprocessor command ring
constexpr uint32_t RAM_CMD_SIZE = 4096;

// --- Registers ---------------------------------------------------------------------------

constexpr uint32_t REG_ID = 0x302000;      // reads 0x7C once the chip runs
constexpr uint32_t REG_FRAMES = 0x302004;
constexpr uint32_t REG_CLOCK = 0x302008;
constexpr uint32_t REG_FREQUENCY = 0x30200C;
constexpr uint32_t REG_CPURESET = 0x302020;
constexpr uint32_t REG_HCYCLE = 0x30202C;
constexpr uint32_t REG_HOFFSET = 0x302030;
constexpr uint32_t REG_HSIZE = 0x302034;
constexpr uint32_t REG_HSYNC0 = 0x302038;
constexpr uint32_t REG_HSYNC1 = 0x30203C;
constexpr uint32_t REG_VCYCLE = 0x302040;
constexpr uint32_t REG_VOFFSET = 0x302044;
constexpr uint32_t REG_VSIZE = 0x302048;
constexpr uint32_t REG_VSYNC0 = 0x30204C;
constexpr uint32_t REG_VSYNC1 = 0x302050;
constexpr uint32_t REG_DLSWAP = 0x302054;
constexpr uint32_t REG_ROTATE = 0x302058;
constexpr uint32_t REG_SWIZZLE = 0x302064;
constexpr uint32_t REG_CSPREAD = 0x302068;
constexpr uint32_t REG_PCLK_POL = 0x30206C;
constexpr uint32_t REG_PCLK = 0x302070;
constexpr uint32_t REG_TAG_X = 0x302074;
constexpr uint32_t REG_TAG_Y = 0x302078;
constexpr uint32_t REG_TAG = 0x30207C;
constexpr uint32_t REG_INT_FLAGS = 0x3020A8; // cleared by reading
constexpr uint32_t REG_INT_EN = 0x3020AC;
constexpr uint32_t REG_INT_MASK = 0x3020B0;
constexpr uint32_t REG_CMD_READ = 0x3020F8;
constexpr uint32_t REG_CMD_WRITE = 0x3020FC;
constexpr uint32_t REG_CMD_DL = 0x302100;
constexpr uint32_t REG_CMDB_SPACE = 0x302574;
constexpr uint32_t REG_CMDB_WRITE = 0x302578;

constexpr uint8_t REG_ID_VALUE = 0x7C;
constexpr uint32_t DLSWAP_FRAME = 2;        // swap the display lists at the next frame end
constexpr uint32_t CMDB_SPACE_IDLE = 0xFFC; // REG_CMDB_SPACE of an empty ring
constexpr uint32_t CMD_READ_FAULT = 0xFFF;  // REG_CMD_READ after a coprocessor fault
constexpr uint32_t CPURESET_COPRO = 1;      // REG_CPURESET bit 0: coprocessor held in reset

// REG_INT_FLAGS / REG_INT_MASK bits.
constexpr uint32_t INT_SWAP = 0x01;
constexpr uint32_t INT_TOUCH = 0x02;
constexpr uint32_t INT_TAG = 0x04;
constexpr uint32_t INT_SOUND = 0x08;
constexpr uint32_t INT_PLAYBACK = 0x10;
constexpr uint32_t INT_CMDEMPTY = 0x20;
constexpr uint32_t INT_CMDFLAG = 0x40;
constexpr uint32_t INT_CONVCOMPLETE = 0x80;

// --- Host commands (three bytes: command, parameter, 0) ----------------------------------

constexpr uint8_t HOST_ACTIVE = 0x00;
constexpr uint8_t HOST_STANDBY = 0x41;
constexpr uint8_t HOST_SLEEP = 0x42;
constexpr uint8_t HOST_PWRDOWN = 0x43;
constexpr uint8_t HOST_CLKEXT = 0x44;
constexpr uint8_t HOST_CLKINT = 0x48;
constexpr uint8_t HOST_CLKSEL = 0x61; // parameter: multiplier | PLL range << 6
constexpr uint8_t HOST_RST_PULSE = 0x68;
constexpr uint8_t CLKSEL_RANGE_SHIFT = 6;

// --- SPI framing ---------------------------------------------------------------------------

constexpr uint8_t SPI_WRITE = 0x80;         // first header byte of a write
constexpr uint8_t SPI_ADDRESS_HIGH = 0x3F;  // address bits 21..16 in the first header byte

// --- Display list ----------------------------------------------------------------------------

enum Primitive : uint32_t
{
    BITMAPS = 1, POINTS = 2, LINES = 3, LINE_STRIP = 4, EDGE_STRIP_R = 5, EDGE_STRIP_L = 6,
    EDGE_STRIP_A = 7, EDGE_STRIP_B = 8, RECTS = 9
};
enum BitmapFormat : uint32_t
{
    ARGB1555 = 0, L1 = 1, L4 = 2, L8 = 3, RGB332 = 4, ARGB2 = 5, ARGB4 = 6, RGB565 = 7,
    TEXT8X8 = 9, TEXTVGA = 10, BARGRAPH = 11, PALETTED565 = 14, PALETTED4444 = 15,
    PALETTED8 = 16, L2 = 17
};
enum BlendFactor : uint32_t
{
    ZERO = 0, ONE = 1, SRC_ALPHA = 2, DST_ALPHA = 3, ONE_MINUS_SRC_ALPHA = 4, ONE_MINUS_DST_ALPHA = 5
};
enum TestFunc : uint32_t
{
    NEVER = 0, LESS = 1, LEQUAL = 2, GREATER = 3, GEQUAL = 4, EQUAL = 5, NOTEQUAL = 6, ALWAYS = 7
};
enum StencilAction : uint32_t { KEEP = 1, REPLACE = 2, INCR = 3, DECR = 4, INVERT = 5 };
enum Filter : uint32_t { NEAREST = 0, BILINEAR = 1 };
enum Wrap : uint32_t { BORDER = 0, REPEAT = 1 };

namespace detail
{
constexpr uint32_t kOpcodeShift = 24;
constexpr uint32_t Op(uint32_t opcode, uint32_t fields) { return (opcode << kOpcodeShift) | fields; }
constexpr uint32_t Signed(int32_t value, uint32_t bits) { return static_cast<uint32_t>(value) & ((1u << bits) - 1); }
constexpr uint32_t kVertex2f = 1u << 30, kVertex2ii = 2u << 30;
} // namespace detail

constexpr uint32_t DISPLAY() { return detail::Op(0x00, 0); }
constexpr uint32_t BITMAP_SOURCE(uint32_t address) { return detail::Op(0x01, address & 0x3FFFFF); }
constexpr uint32_t CLEAR_COLOR_RGB(uint32_t r, uint32_t g, uint32_t b) { return detail::Op(0x02, (r << 16) | (g << 8) | b); }
constexpr uint32_t TAG(uint32_t tag) { return detail::Op(0x03, tag & 0xFF); }
constexpr uint32_t COLOR_RGB(uint32_t r, uint32_t g, uint32_t b) { return detail::Op(0x04, (r << 16) | (g << 8) | b); }
constexpr uint32_t BITMAP_HANDLE(uint32_t handle) { return detail::Op(0x05, handle & 0x1F); }
constexpr uint32_t CELL(uint32_t cell) { return detail::Op(0x06, cell & 0x7F); }
constexpr uint32_t BITMAP_LAYOUT(uint32_t format, uint32_t stride, uint32_t height)
{
    return detail::Op(0x07, (format << 19) | ((stride & 0x3FF) << 9) | (height & 0x1FF));
}
constexpr uint32_t BITMAP_SIZE(uint32_t filter, uint32_t wrapX, uint32_t wrapY, uint32_t width, uint32_t height)
{
    return detail::Op(0x08, (filter << 20) | (wrapX << 19) | (wrapY << 18) | ((width & 0x1FF) << 9) | (height & 0x1FF));
}
constexpr uint32_t ALPHA_FUNC(uint32_t func, uint32_t ref) { return detail::Op(0x09, (func << 8) | ref); }
constexpr uint32_t STENCIL_FUNC(uint32_t func, uint32_t ref, uint32_t mask)
{
    return detail::Op(0x0A, (func << 16) | (ref << 8) | mask);
}
constexpr uint32_t BLEND_FUNC(uint32_t src, uint32_t dst) { return detail::Op(0x0B, (src << 3) | dst); }
constexpr uint32_t STENCIL_OP(uint32_t fail, uint32_t pass) { return detail::Op(0x0C, (fail << 3) | pass); }
constexpr uint32_t POINT_SIZE(uint32_t radius16) { return detail::Op(0x0D, radius16 & 0x1FFF); } // 1/16 pixel
constexpr uint32_t LINE_WIDTH(uint32_t width16) { return detail::Op(0x0E, width16 & 0xFFF); }    // 1/16 pixel
constexpr uint32_t CLEAR_COLOR_A(uint32_t a) { return detail::Op(0x0F, a & 0xFF); }
constexpr uint32_t COLOR_A(uint32_t a) { return detail::Op(0x10, a & 0xFF); }
constexpr uint32_t CLEAR_STENCIL(uint32_t s) { return detail::Op(0x11, s & 0xFF); }
constexpr uint32_t CLEAR_TAG(uint32_t t) { return detail::Op(0x12, t & 0xFF); }
constexpr uint32_t STENCIL_MASK(uint32_t mask) { return detail::Op(0x13, mask & 0xFF); }
constexpr uint32_t TAG_MASK(uint32_t mask) { return detail::Op(0x14, mask & 1); }
// Bitmap transform coefficients: 8.8 fixed point (A, B, D, E), 15.8 (C, F).
constexpr uint32_t BITMAP_TRANSFORM_A(int32_t a) { return detail::Op(0x15, detail::Signed(a, 17)); }
constexpr uint32_t BITMAP_TRANSFORM_B(int32_t b) { return detail::Op(0x16, detail::Signed(b, 17)); }
constexpr uint32_t BITMAP_TRANSFORM_C(int32_t c) { return detail::Op(0x17, detail::Signed(c, 24)); }
constexpr uint32_t BITMAP_TRANSFORM_D(int32_t d) { return detail::Op(0x18, detail::Signed(d, 17)); }
constexpr uint32_t BITMAP_TRANSFORM_E(int32_t e) { return detail::Op(0x19, detail::Signed(e, 17)); }
constexpr uint32_t BITMAP_TRANSFORM_F(int32_t f) { return detail::Op(0x1A, detail::Signed(f, 24)); }
constexpr uint32_t SCISSOR_XY(uint32_t x, uint32_t y) { return detail::Op(0x1B, ((x & 0x7FF) << 11) | (y & 0x7FF)); }
constexpr uint32_t SCISSOR_SIZE(uint32_t w, uint32_t h) { return detail::Op(0x1C, ((w & 0xFFF) << 12) | (h & 0xFFF)); }
constexpr uint32_t CALL(uint32_t index) { return detail::Op(0x1D, index & 0xFFFF); }
constexpr uint32_t JUMP(uint32_t index) { return detail::Op(0x1E, index & 0xFFFF); }
constexpr uint32_t BEGIN(uint32_t primitive) { return detail::Op(0x1F, primitive & 0xF); }
constexpr uint32_t COLOR_MASK(uint32_t r, uint32_t g, uint32_t b, uint32_t a)
{
    return detail::Op(0x20, (r << 3) | (g << 2) | (b << 1) | a);
}
constexpr uint32_t END() { return detail::Op(0x21, 0); }
constexpr uint32_t SAVE_CONTEXT() { return detail::Op(0x22, 0); }
constexpr uint32_t RESTORE_CONTEXT() { return detail::Op(0x23, 0); }
constexpr uint32_t RETURN() { return detail::Op(0x24, 0); }
constexpr uint32_t MACRO(uint32_t m) { return detail::Op(0x25, m & 1); }
constexpr uint32_t CLEAR(uint32_t color, uint32_t stencil, uint32_t tag)
{
    return detail::Op(0x26, (color << 2) | (stencil << 1) | tag);
}
constexpr uint32_t VERTEX_FORMAT(uint32_t frac) { return detail::Op(0x27, frac & 7); } // VERTEX2F units: 1/2^frac pixel
constexpr uint32_t BITMAP_LAYOUT_H(uint32_t strideHigh, uint32_t heightHigh)
{
    return detail::Op(0x28, ((strideHigh & 3) << 2) | (heightHigh & 3));
}
constexpr uint32_t BITMAP_SIZE_H(uint32_t widthHigh, uint32_t heightHigh)
{
    return detail::Op(0x29, ((widthHigh & 3) << 2) | (heightHigh & 3));
}
constexpr uint32_t PALETTE_SOURCE(uint32_t address) { return detail::Op(0x2A, address & 0x3FFFFF); }
constexpr uint32_t VERTEX_TRANSLATE_X(int32_t x16) { return detail::Op(0x2B, detail::Signed(x16, 17)); }
constexpr uint32_t VERTEX_TRANSLATE_Y(int32_t y16) { return detail::Op(0x2C, detail::Signed(y16, 17)); }
constexpr uint32_t NOP() { return detail::Op(0x2D, 0); }
// A vertex in VERTEX_FORMAT units (1/16 pixel by default), -16384..16383.
constexpr uint32_t VERTEX2F(int32_t x, int32_t y)
{
    return detail::kVertex2f | (detail::Signed(x, 15) << 15) | detail::Signed(y, 15);
}
// A vertex in whole pixels, 0..511, with a bitmap handle and cell.
constexpr uint32_t VERTEX2II(uint32_t x, uint32_t y, uint32_t handle = 0, uint32_t cell = 0)
{
    return detail::kVertex2ii | ((x & 0x1FF) << 21) | ((y & 0x1FF) << 12) | ((handle & 0x1F) << 7) | (cell & 0x7F);
}

constexpr int32_t kSubpixels = 16;      // VERTEX2F units per pixel at the default format
constexpr int32_t kTransformOne = 256;  // 1.0 in the 8.8 bitmap transform coefficients

// --- Coprocessor commands ------------------------------------------------------------------

constexpr uint32_t CMD_DLSTART = 0xFFFFFF00;
constexpr uint32_t CMD_SWAP = 0xFFFFFF01;
constexpr uint32_t CMD_INTERRUPT = 0xFFFFFF02;
constexpr uint32_t CMD_BGCOLOR = 0xFFFFFF09;
constexpr uint32_t CMD_FGCOLOR = 0xFFFFFF0A;
constexpr uint32_t CMD_GRADIENT = 0xFFFFFF0B;
constexpr uint32_t CMD_TEXT = 0xFFFFFF0C;
constexpr uint32_t CMD_BUTTON = 0xFFFFFF0D;
constexpr uint32_t CMD_PROGRESS = 0xFFFFFF0F;
constexpr uint32_t CMD_MEMCRC = 0xFFFFFF18;
constexpr uint32_t CMD_REGREAD = 0xFFFFFF19;
constexpr uint32_t CMD_MEMWRITE = 0xFFFFFF1A;
constexpr uint32_t CMD_MEMSET = 0xFFFFFF1B;
constexpr uint32_t CMD_MEMZERO = 0xFFFFFF1C;
constexpr uint32_t CMD_MEMCPY = 0xFFFFFF1D;
constexpr uint32_t CMD_APPEND = 0xFFFFFF1E;
constexpr uint32_t CMD_INFLATE = 0xFFFFFF22;
constexpr uint32_t CMD_GETPTR = 0xFFFFFF23;
constexpr uint32_t CMD_LOADIMAGE = 0xFFFFFF24;
constexpr uint32_t CMD_GETPROPS = 0xFFFFFF25;
constexpr uint32_t CMD_LOADIDENTITY = 0xFFFFFF26;
constexpr uint32_t CMD_TRANSLATE = 0xFFFFFF27;
constexpr uint32_t CMD_SCALE = 0xFFFFFF28;
constexpr uint32_t CMD_ROTATE = 0xFFFFFF29;
constexpr uint32_t CMD_SETMATRIX = 0xFFFFFF2A;
constexpr uint32_t CMD_SETFONT = 0xFFFFFF2B;
constexpr uint32_t CMD_NUMBER = 0xFFFFFF2E;
constexpr uint32_t CMD_COLDSTART = 0xFFFFFF32;
constexpr uint32_t CMD_GETMATRIX = 0xFFFFFF33;
constexpr uint32_t CMD_SETROTATE = 0xFFFFFF36;
constexpr uint32_t CMD_SETBASE = 0xFFFFFF38;
constexpr uint32_t CMD_MEDIAFIFO = 0xFFFFFF39;
constexpr uint32_t CMD_PLAYVIDEO = 0xFFFFFF3A;
constexpr uint32_t CMD_ROMFONT = 0xFFFFFF3F;
constexpr uint32_t CMD_SETBITMAP = 0xFFFFFF43;

// CMD_TEXT / CMD_NUMBER / CMD_LOADIMAGE options.
constexpr uint32_t OPT_CENTERX = 512;
constexpr uint32_t OPT_CENTERY = 1024;
constexpr uint32_t OPT_CENTER = OPT_CENTERX | OPT_CENTERY;
constexpr uint32_t OPT_RIGHTX = 2048;
constexpr uint32_t OPT_NODL = 2; // CMD_LOADIMAGE: decode only, no display list words

constexpr int32_t kFixedOne = 65536; // 1.0 in the coprocessor's 16.16 matrix arguments
constexpr uint32_t kAngleTurn = 65536; // CMD_ROTATE: a full turn

// Two 16-bit values in one command word, the first in the low half.
constexpr uint32_t PAIR(int32_t low, int32_t high)
{
    return (static_cast<uint32_t>(low) & 0xFFFF) | (static_cast<uint32_t>(high) << 16);
}

} // namespace ft812
