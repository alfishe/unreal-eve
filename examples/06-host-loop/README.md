# 06 — the host loop

How the chip lives inside an emulator. A 3.5 MHz CPU (50 host frames per second) runs a program that waits for `INT_N`, reads `REG_INT_FLAGS` (which clears it) and sends the next picture of a moving square at each display list swap.

## How it works

- **Exact clock conversion.** `ClockBridge` turns CPU ticks into system clocks as `ticks × chip Hz / CPU Hz` and carries the remainder, so the two clocks never drift apart.
- **Catch-up before the bus.** Before every bus access the chip is advanced to the CPU's present (`sync`); bus accesses then cost CPU time (`kBusAccessTicks`).
- **Waiting without polling.** While `INT_N` is high, the CPU jumps to the chip's next event (`EveClocksToNextEvent`, converted back to CPU ticks and rounded up) or to the end of the host frame.
- **Drawing on and off.** The same second runs with the frame buffer drawn and with `EveSetOutput(..., drawing = 0)`: frames, `REG_FRAMES` and interrupts are the same; only the host time differs.

The interrupt count is one higher than the frame count: the boot sequence's own swap raises the first one.

## Output

```
wrote host_loop.bmp (640 x 480)
drawing:     frames 57, REG_FRAMES 57, interrupts handled 58, host time 3623 us
timing only: frames 57, REG_FRAMES 57, interrupts handled 58, host time 277 us
ok
```

`host_loop.bmp`: the last picture. The host times depend on the machine.

See [docs/examples.md](../../docs/examples.md) for all examples and [docs/usage.md](../../docs/usage.md) for the API.
