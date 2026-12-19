# 07 — snapshots

A snapshot is the control state (`EveSaveState`, fixed size) plus the contents of the eight memory regions (`EveGetRegion`), which the host copies itself.

## How it works

1. An animation runs through the coprocessor: every frame, a new display list with four moving squares and a `CMD_SWAP`.
2. After five frames, with the next frame's commands queued, the program takes a snapshot and runs ten more frames, recording a checksum of each picture.
3. It restores the snapshot - every region copied back, `EveMemoryRestored`, then `EveLoadState` - and runs the same ten frames again. The checksums must be equal.
4. Dirty pages: after `EveClearDirty`, 10 000 bytes are written into `RAM_G` over SPI; exactly the three 4 KB pages they touch are marked. A host that saves often copies only those.

## Output

```
state 9960 bytes; regions: RAM_G 1048576 DL0 8192 DL1 8192 REG 4096 CMD 4096 SPECIAL 4096 SCREENSHOT 16384 INFLIGHT 1114112
restored to clock 4190400 (was 4190400)
frame  0: 2D5630E710E0DC83 2D5630E710E0DC83 same
...
frame  9: C75798766602C203 C75798766602C203 same
RAM_G pages dirty after writing 10000 bytes: 3 (expected 3)
ok
```

Console only. The state size may differ between platforms and versions; the checksums depend only on the pictures.

See [docs/examples.md](../../docs/examples.md) for all examples and [docs/usage.md](../../docs/usage.md) for the API.
