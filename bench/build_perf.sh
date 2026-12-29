#!/bin/sh
set -eu
FTLC="${HOME}/.local/bin/ftlc"
REVET_FTLC="${HOME}/revet-ftlc/build/tools/revet"

# 1. Build full Revet app with FTLC (runs codegen + builds build/revet)
"$REVET_FTLC" build --ftlc

SRCS="${HOME}/revet-ftlc/src/compression.cpp ${HOME}/revet-ftlc/src/json.cpp ${HOME}/revet-ftlc/src/reactor.cpp ${HOME}/revet-ftlc/src/web.cpp ${HOME}/revet-ftlc/src/web_templates.cpp ${HOME}/revet-ftlc/vendor/simdjson/simdjson.cpp src/pipe_engine.cpp src/store.cpp app/components/render_ui.cpp"

INC="-DREVET_DB_SQLITE -Isrc -Ibuild/generated -Ibuild/ftlc/sqlite -I${HOME}/revet-ftlc/include -I${HOME}/revet-ftlc/vendor/simdjson -I${HOME}/revet-ftlc/vendor/ctre/include -I/opt/homebrew/opt/openssl@3/include -I/opt/homebrew/include -Ibuild/ftlc/zinc"
LIBS="-L/opt/homebrew/opt/openssl@3/lib -L/opt/homebrew/lib -lcrypto -lsodium -lz -lsqlite3"

# shellcheck disable=SC2086
"$FTLC" --cache -std=c++23 -Os -w -D"__API_AVAILABLE(...)=" $INC bench/bench_pipedream.cpp $SRCS $LIBS -o build/ftlc/bench_pipedream
# shellcheck disable=SC2086
"$FTLC" --cache -std=c++23 -Os -w -D"__API_AVAILABLE(...)=" $INC tests/parity_pipedream.cpp $SRCS $LIBS -o build/ftlc/parity_pipedream
"$FTLC" --cache -std=c++23 -Os -w -Isrc tests/test_pipe_engine.cpp src/pipe_engine.cpp -o build/ftlc/test_pipe_engine
