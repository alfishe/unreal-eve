# 08 — inspection

The calls a debugger or profiler uses. None of them changes the chip. The program draws a band of 40 large blended discs, so that its lines cost more than the others, then looks at the chip.

## How it works

- `EvePeek` reads `REG_INT_FLAGS` twice: the flags stay, where a bus read would clear them.
- `EveGetDisplayList` returns the list on screen (all 2048 words), `EveDisassemble` turns words into text.
- `EveGetCoprocessor`: ring pointers, phase, current matrix.
- `EveSetLineBudgetMargin(20)` sets the warning threshold to 80 % of a line's clocks; `EveGetFrameMetrics` summarises the last frame (worst line, lines over the warning and over the budget), `EveGetLineCost` gives one line: commands, fill clocks, total against the budget.
- `EveProbePixel` says which display list command last wrote a pixel.

## Output

```
REG_INT_FLAGS by EvePeek: 21, again 21; INT_N low (asserted)
display list on screen, the first words of 2048:
     0  02000080  CLEAR_COLOR_RGB(0, 0, 128)
     1  26000007  CLEAR(1, 1, 1)
...
frame 2: 480 lines measured (all drawn), budget 1600 clocks per line (warning above 1280)
  worst line 240: 435 clocks; lines over the warning 0, over the budget 0
  line 240: 87 commands, 348 fill clocks, 435 total of 1600
  line 20: 87 commands, 40 fill clocks, 127 total of 1600
pixel (20, 20): 000080, last written by command 1: CLEAR(1, 1, 1)
pixel (80, 240): FA16E6, last written by command 16: VERTEX2F(2240, 3840)
ok
```

Console only.

See [docs/examples.md](../../docs/examples.md) for all examples and [docs/usage.md](../../docs/usage.md) for the API.
