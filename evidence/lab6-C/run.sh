#!/bin/bash
set -eu
testdir=$(cd "$(dirname "$0")" && pwd)
cd "${1:-code}"
tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
gcc -std=gnu99 -O2 -fno-builtin -D__riscv_xlen=64 -Ilibs -Ikern/{schedule,process,trap,mm,libs,debug,driver,sync} "$testdir/stride_test.c" -o "$tmp"
"$tmp"
