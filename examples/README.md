# Examples

Eight small programs, one per folder, each with a README. The overview, how to build and run them and what the shared headers in [`common/`](common) do: [docs/examples.md](../docs/examples.md).

```bash
cmake -S . -B build && cmake --build build
ctest --test-dir build
```
