# 09 — coprocessor time

How long coprocessor commands take. By default every command completes as soon as it is in the ring; with `EveSetCoprocessorTiming(chip, EVE_COPRO_TIMING_FIRMWARE)` each takes the system clocks the chip's firmware spends on it, and `REG_CMD_READ` moves when it is done.

## How it works

- **Two chips.** One runs with firmware timing, the other with the default instant timing; both get the same commands.
- **Timing a command.** The coprocessor is left idle for a while, the command is written to `REG_CMDB_WRITE`, and the chip runs event by event (`EveClocksToNextEvent`: the coprocessor's next step is an event) until `REG_CMD_READ` equals `REG_CMD_WRITE`. The clocks are counted with `EveTotalClocks`. Each time includes the wake from idle (34 clocks after a long idle).
- **A command in two pieces.** `CMD_BGCOLOR`'s code is written, then its color 10000 clocks later. The firmware does the work before the parameter, waits in a loop that looks at `REG_CMD_WRITE` every 36 clocks, and finishes shortly after the color comes.

## Output

```
ROM image: loaded
command                  clocks       us  instant
CMD_DLSTART                  93      1.9        0
CMD_BGCOLOR                 113      2.4        0
CMD_MEMSET 4 KB            1518     31.6        0
CMD_ROTATE                  465      9.7        0
CMD_PROGRESS               2444     50.9        0
CMD_TEXT "Hello"           1185     24.7        0
CMD_BUTTON "OK"            3348     69.8        0
CMD_BGCOLOR in two pieces: done 38 clocks after its color came
ok
```

Microseconds at the 48 MHz system clock. Without the ROM image the text and the button are left out.

See [docs/usage.md](../../docs/usage.md#4-time) for what firmware timing covers and [docs/examples.md](../../docs/examples.md) for all examples.
