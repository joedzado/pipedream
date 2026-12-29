#!/bin/sh
# Runs the FTLC-built Pipe Dream Revet server on 127.0.0.1:3210.
cd "$(dirname "$0")/.." || exit 1
export REVET_BIND="${REVET_BIND:-127.0.0.1}"
touch .env.local
chmod 600 .env.local
grep -q '^REVET_COOKIE_KEY=' .env.local || printf 'REVET_COOKIE_KEY=%s\n' "$(openssl rand -hex 32)" >> .env.local
set -a
. ./.env.local
set +a
exec ./build/revet --port "${1:-3210}"
