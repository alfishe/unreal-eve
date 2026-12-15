# 05 — images and decoders

The program builds a 96 × 64 PNG file in memory (truecolor, four colored quarters) and sends it after `CMD_LOADIMAGE`. The coprocessor checks the file as the chip would, decodes it into `RAM_G` as RGB565 and appends `BITMAP_SOURCE`, `BITMAP_LAYOUT` and `BITMAP_SIZE` for the current handle to the display list, so a `VERTEX2II` draws it.

## How it works

It runs twice:

1. with the built-in PNG decoder (`EveConfig.decoders` = NULL);
2. with a decoder of the host: an `EveImageDecoder` whose `Probe` and `Decode` count the calls and pass them to `EveBuiltinPng()`. A host puts its own decoder (or a platform one) behind the same two functions; the library still applies the chip's rules and decides the layout.

Both runs must give the same four colors. A build with `EVE_DECODER_PNG=EXTERNAL` has no built-in PNG decoder to wrap; the example says so and exits.

## Output

```
PNG file: 18564 bytes
built-in decoder
wrote loadimage.bmp (640 x 480)
  quarter 0: FF0000 ok
...
host decoder
  host decoder: probe 96 x 64, layout 1, bit depth 8
...
  host decoder calls: 1 probe, 1 decode
ok
```

`loadimage.bmp`.

See [docs/examples.md](../../docs/examples.md) for all examples and [docs/usage.md](../../docs/usage.md) for the API.
