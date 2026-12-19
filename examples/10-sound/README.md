# 10 — sound

The FT812 mixes two sources into one mono output at 48 kHz: the sound effects (`REG_SOUND`, `REG_PLAY`), whose instruments and percussion live in the ROM image, and sample playback from `RAM_G` (`REG_PLAYBACK_*`). The library makes every output sample as time advances; the host asks it to keep them with `EveSetAudioOutput` and takes them with `EveReadAudio`.

## How it works

1. `EveSetAudioOutput(chip, 4 s of samples)`: the library keeps that many samples, dropping the oldest when the host does not read.
2. The piano plays C E G C, a note every 12 frames: each `REG_PLAY` write ends the note before it. The program waits for `INT_SOUND`, raised when the last note has died away; `REG_PLAY` then reads 0. A cowbell follows.
3. Half a second of a 440 Hz tone, 8-bit signed at 11 025 Hz, goes into `RAM_G` and plays once; the chip resamples it to 48 kHz. `INT_PLAYBACK` comes when `REG_PLAYBACK_READPTR` reaches the end.
4. After every frame the program moves the new samples out with `EveReadAudio`, as a host that feeds a sound card would, and finally writes them all to `sound.wav`.

Without the ROM image (`rom/ft81x.rom` or `$EVE_ROM_PATH`) the effects have no data and are silent; the playback works the same.

## Output

```
ROM image: loaded
piano: last note rang 84 more frames, REG_PLAY 0
cowbell: 6 frames
tone: 29 frames, REG_PLAYBACK_READPTR 0x11588 (the end: 0x11588)
sound.wav: 140011 samples (2.92 s); peaks: piano 19078, tone 19440
ok
```

`sound.wav` (mono, 16-bit, 48 kHz) plays in any audio player.

See [docs/examples.md](../../docs/examples.md) for all examples and [docs/usage.md](../../docs/usage.md) for the API.
