#!/bin/sh
# Stage the toolchain inside the repo. Nothing is installed on the host.
#
#   ./setup.sh            every component
#   ./setup.sh cc65       one component
#
# cc65's ca65 and ld65 assemble the System Card records (cards/tools/image.py,
# cards/tools/cardmap.py). Sources land in tools/toolchains/src/<name> at a
# pinned commit; build products in tools/toolchains/<name>/. Bumping a pin
# means rebuilding every card image byte exact, so pins change deliberately and
# nowhere else. The pin is the one the card was filed against in rondoofblood's
# setup.sh.
set -eu
top="$(cd "$(dirname "$0")" && pwd)"
tc="$top/tools/toolchains"
mkdir -p "$tc/src"
jobs="$(sysctl -n hw.ncpu 2>/dev/null || nproc)"

CC65_URL=https://github.com/cc65/cc65
CC65_PIN=77b6484615427746e55fda2755c9cbc320a1fb51      # master, 2026-11-03

fetch() { # name url pin
    d="$tc/src/$1"
    if [ ! -d "$d/.git" ]; then
        git init -q "$d"
        git -C "$d" remote add origin "$2"
    fi
    if [ "$(git -C "$d" rev-parse -q --verify HEAD 2>/dev/null || true)" != "$3" ]; then
        git -C "$d" fetch -q --depth 1 origin "$3"
        git -C "$d" checkout -q --force "$3"
    fi
    return 0
}

build_cc65() {
    fetch cc65 "$CC65_URL" "$CC65_PIN"
    make -C "$tc/src/cc65/src" -j "$jobs" ca65 ld65 >/dev/null
    mkdir -p "$tc/cc65"
    for t in ca65 ld65; do
        cp "$tc/src/cc65/bin/$t" "$tc/cc65/.$t.new"
        mv "$tc/cc65/.$t.new" "$tc/cc65/$t"
    done
    "$tc/cc65/ca65" --version 2>&1 | head -1
}

if [ $# -eq 0 ]; then
    build_cc65
else
    for c in "$@"; do
        case "$c" in
            cc65) build_cc65 ;;
            *) echo "unknown component: $c" >&2; exit 2 ;;
        esac
    done
fi
