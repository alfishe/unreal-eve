# 02 — display list primitives

One display list that uses most of the graphics engine: antialiased points and lines, a line strip, a rectangle with rounded corners, an edge strip filling the area below a polyline, a half-transparent overlay (the default `SRC_ALPHA` / `ONE_MINUS_SRC_ALPHA` blend), a rectangle cut by `SCISSOR_XY` / `SCISSOR_SIZE`, a square cut to a disc by the stencil buffer, and a subroutine reached twice with `CALL`, moved by `VERTEX_TRANSLATE_X`.

## How it works

- Coordinates are in pixels and written with `VERTEX2F` in 1/16 pixel (`kSubpixels`).
- `POINT_SIZE` is a radius and `LINE_WIDTH` half a width, both in 1/16 pixel; for `RECTS`, `LINE_WIDTH` rounds the corners.
- `SAVE_CONTEXT` / `RESTORE_CONTEXT` keep the scissor and stencil settings to their own part of the list.
- The stencil pass draws the disc with `COLOR_MASK(0, 0, 0, 0)` and `STENCIL_OP(KEEP, REPLACE)`, then the square is drawn with `STENCIL_FUNC(EQUAL, 1, 255)`.
- The subroutine sits at word 200 of the list, after `DISPLAY`, and ends with `RETURN`.
- `Host::ShowDisplayList` writes the words to `RAM_DL`, requests the swap and runs two frames.

## Output

```
wrote display_list.bmp (640 x 480)
background                   (  3,   3): 202028 ok
point centre                 ( 80,  80): FF4040 ok
...
second call                  (580, 250): 00FFFF ok
ok
```

`display_list.bmp`.

See [docs/examples.md](../../docs/examples.md) for all examples and [docs/usage.md](../../docs/usage.md) for the API.
