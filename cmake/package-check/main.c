/* unreal-eve - a plain C host of the installed package: the headers are found, the
 * library links, the chip wakes up and answers its ID over SPI. Exits non-zero on a
 * failure. */
#include "eve/eve.h"

#include <stdint.h>
#include <stdio.h>

#define EXTERNAL_CLOCK_HZ 8000000u /* crystal on the board */
#define HOST_ACTIVE 0x00u          /* host command ACTIVE */
#define REG_ID 0x302000u           /* reads 0x7C once the chip runs */
#define REG_ID_VALUE 0x7Cu
#define SPI_ADDRESS_HIGH_MASK 0x3Fu /* address bits 21..16 in the first header byte */
#define POLL_CLOCKS 1000u           /* system clocks between two polls */
#define MAX_POLLS 1000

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

static void HostCommand(EveChip* chip, uint8_t command)
{
    EveSelect(chip, 1);
    EveExchange(chip, command);
    EveExchange(chip, 0);
    EveExchange(chip, 0);
    EveSelect(chip, 0);
}

static uint8_t Read8(EveChip* chip, uint32_t address)
{
    uint8_t value;
    EveSelect(chip, 1);
    EveExchange(chip, (uint8_t)((address >> 16) & SPI_ADDRESS_HIGH_MASK));
    EveExchange(chip, (uint8_t)(address >> 8));
    EveExchange(chip, (uint8_t)address);
    EveExchange(chip, 0); /* dummy byte */
    value = EveExchange(chip, 0);
    EveSelect(chip, 0);
    return value;
}

int main(void)
{
    EveBuildInfo info;
    EveConfig config = {0};
    const EveDecoders decoders = MissingDecoders();
    EveChip* chip;
    int polls;

    EveGetBuildInfo(&info);
    if (info.version != EVE_VERSION)
    {
        printf("library version %06X, header %06X\n", (unsigned)info.version, (unsigned)EVE_VERSION);
        return 1;
    }

    config.structSize = sizeof(config);
    config.model = EVE_MODEL_FT812;
    config.externalClockHz = EXTERNAL_CLOCK_HZ;
    config.decoders = &decoders;
    chip = EveCreate(&config);
    if (chip == NULL)
    {
        printf("EveCreate failed: %s\n", EveLastError());
        return 1;
    }
    HostCommand(chip, HOST_ACTIVE);
    for (polls = 0; Read8(chip, REG_ID) != REG_ID_VALUE; ++polls)
    {
        if (polls == MAX_POLLS)
        {
            printf("REG_ID never read 0x7C\n");
            EveDestroy(chip);
            return 1;
        }
        EveAdvance(chip, POLL_CLOCKS);
    }
    EveDestroy(chip);
    printf("package ok\n");
    return 0;
}
