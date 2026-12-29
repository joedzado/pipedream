# Pipe Dream

Clean C++23 WASM + Canvas2D rewrite of the 1990 Windows Entertainment Pack *Pipe Dream*.

**Play now:** https://joedzado.github.io/pipedream/

## Highlights
- **Freestanding WASM engine (`9.9 KB` raw / `4.8 KB` gzipped):** Compiled from `src/pipe_engine.cpp` with `-mexec-model=reactor -Oz -nostdlib` (single 64 KB linear memory page, zero libc/WASI imports).
- **Zero-copy Canvas2D renderer:** Offscreen 23-tile sprite atlas + 70-bit dirty bitmask repaints (`10 µs` click-to-pixel, `35.7 µs` flooz tick draw, `0` gameplay network requests).
- **Full campaign:** 36 levels, 9 sliding 15-puzzle bonus stages, 8 skill tier passwords, wrap borders, reservoirs, one-way pipes, obstacles, and fast-forward.

## Build
```sh
make -j8 wasm
make -j8 ftlc
make -j8 check
```
