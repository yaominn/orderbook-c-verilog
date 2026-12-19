#!/bin/bash
# Runs the Verilog order book (hw/top.v) on every test and compares its output
# with the expected .out file:
#   tests/*.in   encoded to binary with tools/encode.py
#   tests/*.hex  binary written by hand, turned into bytes with tools/hex2bin.py
# and checks that the overflow flag goes up when one side gets more price
# levels than N_LEVELS (32). Needs Icarus Verilog. Run from anywhere.
# Usage: bash tests/run_hw_tests.sh

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root" || exit 1
out="hw/out"
mkdir -p "$out"
failed=0

iverilog -g2012 -o hw/sim hw/tb_book.v hw/top.v hw/book.v hw/level_array.v hw/parser.v \
    2>&1 | grep -v "sensitive to all" || true
[ -f hw/sim ] || { echo "build failed"; exit 1; }

# check NAME BINARY EXPECTED: runs the simulation on BINARY, compares with EXPECTED
check() {
    vvp -n hw/sim +in="$2" +out="$out/$1.txt" > /dev/null
    if diff -q "$out/$1.txt" "$3" > /dev/null; then
        echo "PASS  $1"
    else
        echo "FAIL  $1"
        diff "$out/$1.txt" "$3" | head -6
        failed=1
    fi
}

for input in tests/*.in; do
    name="$(basename "$input" .in)"
    python3 tools/encode.py < "$input" > "$out/$name.bin"
    check "$name" "$out/$name.bin" "tests/$name.out"
done

for input in tests/*.hex; do
    name="$(basename "$input" .hex)"
    python3 tools/hex2bin.py < "$input" > "$out/$name.bin"
    check "$name" "$out/$name.bin" "tests/$name.out"
done

# 33 different bid prices: one more level than the hardware keeps
for i in $(seq 1 33); do echo "ADD $i BUY $((10000 + i)) 1"; done \
    | python3 tools/encode.py > "$out/overflow.bin"
if vvp -n hw/sim +in="$out/overflow.bin" +out="$out/overflow.txt" | grep -q OVERFLOW; then
    echo "PASS  overflow flag"
else
    echo "FAIL  overflow flag did not go up"
    failed=1
fi

exit $failed
