#!/usr/bin/env bash
# Run from any directory. Always build in a disposable copy.
set -euo pipefail
src=$(cd "$(dirname "$0")/.." && pwd)
out=$(mktemp -d "$HOME/lab6-ch1.XXXXXX")
echo "Logs: $out"
tmp=$(mktemp -d)
cleanup() {
    if [[ -n ${pid:-} ]]; then kill "$pid" 2>/dev/null || true; fi
    rm -rf "$tmp"
}
trap cleanup EXIT
tar -C "$src" --exclude=./obj --exclude=./bin --exclude=.git -cf - . | tar -C "$tmp" -xf -
cd "$tmp"
for mode in default_sched_class fifo_class sjf_class hrrn_class priority_class srtf_class preprio_class; do
    make clean >/dev/null
    make -j4 build-ch1bench DEFS="-DCH1_POLICY=$mode" >"$out/$mode.build" 2>&1 || { tail -30 "$out/$mode.build"; exit 1; }
    log="$out/$mode.log"
    err="$out/$mode.stderr"
    echo "Running $mode"
    : >"$log"
    # Use the same serial backend as tools/grade.sh. Do not time out Make.
    qemu-system-riscv64 -machine virt -nographic -bios default -kernel bin/ucore.img \
        -serial "file:$log" -monitor null -no-reboot </dev/null >"$err" 2>&1 &
    pid=$!
    for ((i=0; i<300; i++)); do
        grep -aqE 'init check memory pass|panic at|init memory check mismatch' "$log" && break
        kill -0 "$pid" 2>/dev/null || break
        sleep 0.1
    done
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    unset pid
    if ! grep -aq 'ch1bench pass' "$log" || ! grep -aq 'init check memory pass' "$log"; then
        echo "FAIL $mode: see $log and $err" >&2
        tail -n 35 "$log" "$err" >&2
        exit 1
    fi
    grep -aE 'sched class:|CH1 job|LATE|ch1bench pass|init check memory' "$log"
done
python3 challenge/check.py "$out" | tee "$out/results.txt"
echo "PASS $out"
