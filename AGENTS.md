# pipedream

Self-hosted C++23 rewrite of the 1990 Windows Entertainment Pack *Pipe Dream* on Revet, compiled with FTLC.

## Build & Run

- FTLC release build (~0.8 s): `make -j8 ftlc` (invokes `~/revet-ftlc/build/tools/revet build --ftlc` -> `build/revet`)
- Pre-ship tests (FTLC + Clang strict warnings + ASan/UBSan): `make -j8 check`
- Self-host server (`127.0.0.1:3210`): `./scripts/serve.sh`

## Layout

- `revet.toml` / `src/settings.hpp`: compile-time `#embed` settings (`app.title`, `app.max_sessions`, `app.session_ttl_sec`, `app.max_high_scores`)
- `src/pipe_engine.{hpp,cpp}`: pure C++23 game engine (45-stage campaign table, 8 tier passwords `plam`..`fooz`, 5-piece dispenser, reservoirs, obstacles, one-way pipes, wrap-around borders, End pipe `E`, sliding 15-puzzle bonus stages)
- `src/store.{hpp,cpp}`: bounded 256-session memory store (`condition_variable` SSE wakeup, 2h TTL + LRU eviction) + bounded Top-10 SQLite `high_scores` table (`auto_vacuum=INCREMENTAL`, `journal_size_limit=65536`)
- `app/components/render_ui.cpp`: fractional-flooz SVG renderer (`svg.hpp` / `html.hpp` DSL)
- `app/routes/{index,act,events,site_init}.cpp`: htmx in-place game routes + delta-only SSE live stream
- `app/scripts/pipe.js`: 48-line delegated click/keyboard + `EventSource` DOM patcher
