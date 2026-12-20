#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
gcc -std=gnu99 -O2 -fno-builtin -D__riscv_xlen=64 -Ilibs -Ikern/{schedule,process,trap,mm,libs,debug,driver,sync} challenge/boundaries.c kern/schedule/challenge.c -o "$tmp"
"$tmp"
