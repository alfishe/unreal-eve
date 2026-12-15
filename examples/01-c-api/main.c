/* unreal-eve - example 01: the whole C API path in plain C.
 *
 * Creates a chip, wakes it up with host commands, sets a 640 x 480 mode, writes a display
 * list straight into RAM_DL, swaps it in and runs the chip until one frame has been drawn
 * into a host frame buffer. Writes c_api.ppm and checks a few pixels. */
#include "eve/eve.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* --- The chip as host software sees it (FT81x datasheet and programming guide) --------- */
#define EXTERNAL_CLOCK_HZ 8000000u
#define HOST_ACTIVE 0x00u
#define HOST_CLKEXT 0x44u
#define HOST_CLKSEL 0x61u
#define CLKSEL_MULTIPLIER 6u /* 8 MHz x 6 = 48 MHz system clock */
#define CLKSEL_RANGE 0x40u   /* PLL range bits */
#define SPI_WRITE 0x80u
#define SPI_ADDRESS_HIGH 0x3Fu

#define RAM_DL 0x300000u
#define REG_ID 0x302000u
#define REG_CPURESET 0x302020u
#define REG_HCYCLE 0x30202Cu
#define REG_HOFFSET 0x302030u
#define REG_HSIZE 0x302034u
#define REG_HSYNC0 0x302038u
#define REG_HSYNC1 0x30203Cu
#define REG_VCYCLE 0x302040u
#define REG_VOFFSET 0x302044u
#define REG_VSIZE 0x302048u
#define REG_VSYNC0 0x30204Cu
#define REG_VSYNC1 0x302050u
#define REG_DLSWAP 0x302054u
#define REG_PCLK 0x302070u
#define REG_ID_VALUE 0x7Cu
#define DLSWAP_FRAME 2u

/* 640 x 480: front porch, sync, back porch, visible; pixel clock = 48 MHz / 2. */
#define H_FRONT 16u
#define H_SYNC 96u
#define H_BACK 48u
#define H_VISIBLE 640u
#define V_FRONT 11u
#define V_SYNC 2u
#define V_BACK 31u
#define V_VISIBLE 480u
#define PCLK_DIVIDER 2u

/* Display list words. */
#define CLEAR_COLOR_RGB(r, g, b) ((0x02u << 24) | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#define COLOR_RGB(r, g, b) ((0x04u << 24) | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#define CLEAR(c, s, t) ((0x26u << 24) | ((uint32_t)(c) << 2) | ((uint32_t)(s) << 1) | (uint32_t)(t))
#define BEGIN(p) ((0x1Fu << 24) | (uint32_t)(p))
#define END() (0x21u << 24)
#define DISPLAY() 0u
#define RECTS 9u
#define VERTEX2II(x, y) ((2u << 30) | ((uint32_t)(x) << 21) | ((uint32_t)(y) << 12))

/* The picture: two rectangles on a background, corners in whole pixels. */
#define CHANNEL_MAX 255u /* full intensity of a color channel */
#define BACKGROUND_BLUE 64u
#define RED_X0 100u
#define RED_Y0 100u
#define RED_X1 300u
#define RED_Y1 250u
#define GREEN_X0 250u
#define GREEN_Y0 200u
#define GREEN_X1 500u
#define GREEN_Y1 400u
#define PROBE_INSET 10u /* probes stay this far inside an area */
#define BACKGROUND_RGB BACKGROUND_BLUE
#define RED_RGB 0xFF0000u
#define GREEN_RGB 0x00FF00u

#define POLL_CLOCKS 1000u
#define MAX_POLLS 100000
#define RGB_MASK 0xFFFFFFu

/* Stand-ins for decoders a build left out (EVE_DECODER_* = EXTERNAL): this host loads no
   images, so every stream is refused, as invalid data would be. */
#define REFUSE_STATE_BYTES 16u
static void RefuseBegin(void* state, void* user)
{
    (void)state;
    (void)user;
}
static EveDecodeStatus RefuseRun(void* state, void* user, const uint8_t* in, size_t inSize, size_t* inUsed,
                                 uint8_t* out, size_t outSize, size_t* outWritten)
{
    (void)state, (void)user, (void)in, (void)inSize, (void)inUsed, (void)out, (void)outSize, (void)outWritten;
    return EVE_DECODE_ERROR;
}
static EveDecodeStatus RefuseProbe(void* user, const uint8_t* data, size_t size, EveImageInfo* info)
{
    (void)user, (void)data, (void)size, (void)info;
    return EVE_DECODE_ERROR;
}
static EveDecodeStatus RefuseDecode(void* user, const uint8_t* data, size_t size, uint8_t* pixels, size_t pixelsSize,
                                    uint32_t* palette, size_t paletteEntries)
{
    (void)user, (void)data, (void)size, (void)pixels, (void)pixelsSize, (void)palette, (void)paletteEntries;
    return EVE_DECODE_ERROR;
}
static const EveInflateDecoder kRefuseInflate = {REFUSE_STATE_BYTES, 1, RefuseBegin, RefuseRun, NULL};
static const EveImageDecoder kRefuseImage = {RefuseProbe, RefuseDecode, NULL};

/* NULL for each kind built in, a stand-in for the others. */
static EveDecoders MissingDecoders(void)
{
    EveDecoders decoders = {0};
    decoders.structSize = sizeof(decoders);
    decoders.inflate = EveBuiltinInflate() != NULL ? NULL : &kRefuseInflate;
    decoders.png = EveBuiltinPng() != NULL ? NULL : &kRefuseImage;
    decoders.jpeg = EveBuiltinJpeg() != NULL ? NULL : &kRefuseImage;
    return decoders;
}

static void HostCommand(EveChip* chip, uint8_t command, uint8_t parameter)
{
    EveSelect(chip, 1);
    EveExchange(chip, command);
    EveExchange(chip, parameter);
    EveExchange(chip, 0);
    EveSelect(chip, 0);
}

static void Write(EveChip* chip, uint32_t address, const uint8_t* data, size_t size)
{
    size_t i;
    EveSelect(chip, 1);
    EveExchange(chip, (uint8_t)(SPI_WRITE | ((address >> 16) & SPI_ADDRESS_HIGH)));
    EveExchange(chip, (uint8_t)(address >> 8));
    EveExchange(chip, (uint8_t)address);
    for (i = 0; i < size; ++i)
        EveExchange(chip, data[i]);
    EveSelect(chip, 0);
}

static void Write32(EveChip* chip, uint32_t address, uint32_t value)
{
    const uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    Write(chip, address, bytes, sizeof(bytes));
}

static uint8_t Read8(EveChip* chip, uint32_t address)
{
    uint8_t value;
    EveSelect(chip, 1);
    EveExchange(chip, (uint8_t)((address >> 16) & SPI_ADDRESS_HIGH));
    EveExchange(chip, (uint8_t)(address >> 8));
    EveExchange(chip, (uint8_t)address);
    EveExchange(chip, 0); /* dummy byte */
    value = EveExchange(chip, 0);
    EveSelect(chip, 0);
    return value;
}

static int WaitRegister(EveChip* chip, uint32_t address, uint8_t value)
{
    int polls;
    for (polls = 0; Read8(chip, address) != value; ++polls)
    {
        if (polls == MAX_POLLS)
            return 0;
        EveAdvance(chip, POLL_CLOCKS);
    }
    return 1;
}

/* Run the chip, event by event, until one more frame has been scanned out. */
static void NextFrame(EveChip* chip)
{
    const uint64_t frames = EveCompletedFrames(chip);
    while (EveCompletedFrames(chip) == frames)
        EveAdvance(chip, EveClocksToNextEvent(chip));
}

static uint32_t Pixel(const uint32_t* frame, uint32_t width, uint32_t x, uint32_t y)
{
    return frame[(size_t)y * width + x] & RGB_MASK;
}

static int WritePpm(const char* path, const uint32_t* pixels, uint32_t width, uint32_t height)
{
    size_t i;
    FILE* f = fopen(path, "wb");
    if (f == NULL)
        return 0;
    fprintf(f, "P6\n%u %u\n%u\n", (unsigned)width, (unsigned)height, CHANNEL_MAX);
    for (i = 0; i < (size_t)width * height; ++i)
    {
        const uint8_t rgb[3] = {(uint8_t)(pixels[i] >> 16), (uint8_t)(pixels[i] >> 8), (uint8_t)pixels[i]};
        fwrite(rgb, 1, sizeof(rgb), f);
    }
    return fclose(f) == 0;
}

int main(void)
{
    /* The display list: a dark blue background, a red and a green rectangle (whole-pixel
       corners with VERTEX2II). */
    const uint32_t list[] = {
        CLEAR_COLOR_RGB(0, 0, BACKGROUND_BLUE), CLEAR(1, 1, 1),
        COLOR_RGB(CHANNEL_MAX, 0, 0), BEGIN(RECTS), VERTEX2II(RED_X0, RED_Y0), VERTEX2II(RED_X1, RED_Y1), END(),
        COLOR_RGB(0, CHANNEL_MAX, 0), BEGIN(RECTS), VERTEX2II(GREEN_X0, GREEN_Y0), VERTEX2II(GREEN_X1, GREEN_Y1), END(),
        DISPLAY()};
    const uint32_t hBlank = H_FRONT + H_SYNC + H_BACK, vBlank = V_FRONT + V_SYNC + V_BACK;
    EveConfig config = {0};
    const EveDecoders decoders = MissingDecoders();
    EveBuildInfo info;
    EveTiming timing;
    EveChip* chip;
    uint32_t* frame;
    size_t i;
    int ok;

    EveGetBuildInfo(&info);
    printf("library %u.%u.%u, built-in inflate %u, PNG %u, JPEG %u\n", (unsigned)(info.version >> 16),
           (unsigned)((info.version >> 8) & 0xFF), (unsigned)(info.version & 0xFF), info.builtinInflate,
           info.builtinPng, info.builtinJpeg);

    config.structSize = sizeof(config);
    config.model = EVE_MODEL_FT812;
    config.externalClockHz = EXTERNAL_CLOCK_HZ;
    config.romImage = NULL; /* no fonts needed here */
    config.decoders = &decoders;
    chip = EveCreate(&config);
    if (chip == NULL)
    {
        fprintf(stderr, "EveCreate failed: %s\n", EveLastError());
        return 1;
    }

    /* Wake up: external clock, multiplier, ACTIVE; wait for REG_ID and the engines. */
    HostCommand(chip, HOST_CLKEXT, 0);
    HostCommand(chip, HOST_CLKSEL, CLKSEL_MULTIPLIER | CLKSEL_RANGE);
    HostCommand(chip, HOST_ACTIVE, 0);
    if (!WaitRegister(chip, REG_ID, REG_ID_VALUE) || !WaitRegister(chip, REG_CPURESET, 0))
    {
        fprintf(stderr, "the chip did not start\n");
        EveDestroy(chip);
        return 1;
    }
    printf("system clock %u Hz\n", (unsigned)EveSystemClockHz(chip));

    /* Scan timing, then the pixel clock (the scan starts with it). */
    Write32(chip, REG_HCYCLE, hBlank + H_VISIBLE);
    Write32(chip, REG_HOFFSET, hBlank);
    Write32(chip, REG_HSYNC0, H_FRONT);
    Write32(chip, REG_HSYNC1, H_FRONT + H_SYNC);
    Write32(chip, REG_VCYCLE, vBlank + V_VISIBLE);
    Write32(chip, REG_VOFFSET, vBlank - 1);
    Write32(chip, REG_VSYNC0, V_FRONT - 1);
    Write32(chip, REG_VSYNC1, V_FRONT + V_SYNC - 1);
    Write32(chip, REG_HSIZE, H_VISIBLE);
    Write32(chip, REG_VSIZE, V_VISIBLE);
    Write32(chip, REG_PCLK, PCLK_DIVIDER);

    /* The host owns the frame buffer; the library draws into it line by line. */
    EveGetTiming(chip, &timing);
    printf("mode %u x %u, pixel clock %u Hz, frame %llu clocks\n", timing.hsize, timing.vsize,
           (unsigned)timing.pixelClockHz, (unsigned long long)timing.framePeriodClocks);
    frame = (uint32_t*)calloc((size_t)timing.hsize * timing.vsize, sizeof(uint32_t));
    if (frame == NULL)
    {
        EveDestroy(chip);
        return 1;
    }
    EveSetOutput(chip, frame, timing.hsize, timing.hsize, timing.vsize, 1);

    /* The display list into RAM_DL, swapped in at the next frame end. */
    for (i = 0; i < sizeof(list) / sizeof(list[0]); ++i)
        Write32(chip, RAM_DL + (uint32_t)(i * sizeof(uint32_t)), list[i]);
    Write32(chip, REG_DLSWAP, DLSWAP_FRAME);
    NextFrame(chip); /* the swap happens at the end of this frame */
    NextFrame(chip); /* a whole frame drawn with the new list */
    printf("frames scanned out: %llu\n", (unsigned long long)EveCompletedFrames(chip));

    /* Background, red only, the overlap (green is drawn last), green only. */
    ok = Pixel(frame, timing.hsize, PROBE_INSET, PROBE_INSET) == BACKGROUND_RGB &&
         Pixel(frame, timing.hsize, RED_X0 + PROBE_INSET, RED_Y0 + PROBE_INSET) == RED_RGB &&
         Pixel(frame, timing.hsize, GREEN_X0 + PROBE_INSET, GREEN_Y0 + PROBE_INSET) == GREEN_RGB &&
         Pixel(frame, timing.hsize, GREEN_X1 - PROBE_INSET, GREEN_Y1 - PROBE_INSET) == GREEN_RGB;
    if (!WritePpm("c_api.ppm", frame, timing.hsize, timing.vsize))
        ok = 0;
    else
        printf("wrote c_api.ppm\n");
    printf("%s\n", ok ? "ok" : "unexpected pixels");
    free(frame);
    EveDestroy(chip);
    return ok ? 0 : 1;
}
