#!/usr/bin/env bash
# Run from any directory. Always build in a disposable copy.
set -euo pipefail
src=$(cd "$(dirname "$0")/.." && pwd)
out=$(mktemp -d "$HOME/lab6-ch1.XXXXXX")
echo "Logs: $out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
tar -C "$src" --exclude=./obj --exclude=./bin --exclude=.git -cf - . | tar -C "$tmp" -xf -
cd "$tmp"
for mode in default_sched_class fifo_class sjf_class hrrn_class priority_class srtf_class preprio_class; do
    make clean >/dev/null
    make -j4 build-ch1bench DEFS="-DCH1_POLICY=$mode" >"$out/$mode.build" 2>&1 || { tail -30 "$out/$mode.build"; exit 1; }
    rc=0
    timeout 4s make qemu >"$out/$mode.log" 2>&1 || rc=$?
    [[ $rc == 124 || $rc == 0 ]]
    grep -aE 'sched class:|CH1 job|LATE|ch1bench pass|init check memory' "$out/$mode.log"
    grep -aq 'ch1bench pass' "$out/$mode.log"
    grep -aq 'init check memory pass' "$out/$mode.log"
done
python3 challenge/check.py "$out" | tee "$out/results.txt"
echo "PASS $out"
