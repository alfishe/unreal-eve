# 04 — the coprocessor

Commands go into the coprocessor's ring through `REG_CMDB_WRITE`, in pieces no larger than `REG_CMDB_SPACE` (`Host::Command`). The coprocessor runs them as the chip's time advances; a command that returns a value writes it back into the ring, where the host reads it (`CommandResult`).

## How it works

1. **Memory.** A 64 × 64 ring pattern is packed into a zlib stream (stored blocks, no compressor needed) and sent after `CMD_INFLATE`. `CMD_GETPTR` returns the first address after the inflated data; `CMD_MEMCRC` returns a CRC-32 that is compared with the host's own. `CMD_MEMSET` fills a block, checked the same way.
2. **A display list built by the coprocessor.** After `CMD_DLSTART`, display list words in the ring are copied to the list under construction. The matrix commands describe how the image moves on the screen - move its centre to the origin, rotate by 30°, move the origin to the box centre - and `CMD_SETMATRIX` writes the matching `BITMAP_TRANSFORM` words. `SAVE_CONTEXT` / `RESTORE_CONTEXT` keep the transform off what follows. `CMD_SWAP` swaps the list in.
3. **With the ROM image** (`rom/ft81x.rom`, or `EVE_ROM_PATH`): `CMD_GRADIENT` paints the background, `CMD_TEXT` and `CMD_NUMBER` draw with ROM font 28. Without it they are skipped.
4. **Fault and recovery.** A `CMD_INFLATE` with an invalid stream faults the coprocessor: `REG_CMD_READ` reads `0xFFF` and `EveGetCoprocessor` gives the reason. The recovery holds the coprocessor in reset (`REG_CPURESET` = 1), sets the ring pointers and `REG_CMD_DL` to 0 and releases it; commands then run again.

## Output

```
ROM image: loaded
CMD_INFLATE end (CMD_GETPTR)             ok
CMD_MEMCRC of the inflated image         ok
CMD_MEMSET then CMD_MEMCRC               ok
wrote coprocessor.bmp (640 x 480)
rotated bitmap centre                    ok
CMD_TEXT drew glyphs                     ok
fault: invalid inflate stream
REG_CMD_READ = 0xFFF after the fault     ok
commands run again after the recovery    ok
ok
```

`coprocessor.bmp`: the rotated rings over the gradient, the text and the number (without a ROM image: the rings only).

See [docs/examples.md](../../docs/examples.md) for all examples and [docs/usage.md](../../docs/usage.md) for the API.
