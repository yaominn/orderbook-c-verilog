#!/bin/bash
# fuzz_hw.sh: random differential testing for the Verilog order book.
# For each seed, writes random messages with random_messages.py, then checks
# that the simulation of hw/top.v prints exactly what reference.py prints.
# Stops at the first difference and says how to repeat it. Needs Icarus Verilog.
# Usage: bash tools/fuzz_hw.sh [SEEDS] [COUNT]

seeds="${1:-100}"
count="${2:-2000}"
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root" || exit 1
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

iverilog -g2012 -o "$tmp/sim" hw/tb_book.v hw/top.v hw/book.v hw/level_array.v hw/parser.v \
    2>&1 | grep -v "sensitive to all" || true
[ -f "$tmp/sim" ] || { echo "build failed"; exit 1; }

for seed in $(seq 1 "$seeds"); do
    python3 tools/random_messages.py "$seed" "$count" > "$tmp/in"
    python3 tools/reference.py < "$tmp/in" > "$tmp/expected"
    python3 tools/encode.py < "$tmp/in" > "$tmp/in.bin"
    vvp -n "$tmp/sim" +in="$tmp/in.bin" +out="$tmp/actual" > /dev/null

    if ! cmp -s "$tmp/actual" "$tmp/expected"; then
        echo "FAIL  seed $seed (< is the Verilog book, > is reference.py)"
        diff "$tmp/actual" "$tmp/expected" | head -6
        echo "Repeat it with:"
        echo "  python3 tools/random_messages.py $seed $count > random.in"
        exit 1
    fi
done

echo "PASS  $seeds seeds x $count messages, Verilog book against reference.py"
