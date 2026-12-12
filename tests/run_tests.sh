#!/bin/bash
# Runs every tests/*.in through the program twice, and compares both runs
# with the matching .out:
#   text:    the .in file as it is
#   binary:  the .in file turned into binary by tools/encode.py, read with --binary
# Usage: bash run_tests.sh path/to/program

prog="$1"
dir="$(dirname "$0")"
encoder="$dir/../tools/encode.py"
failed=0

# check NAME EXPECTED: compares what arrives on stdin with the EXPECTED file
check() {
    local result
    if result=$(diff - "$2"); then
        echo "PASS  $1"
    else
        echo "FAIL  $1"
        echo "$result"
        failed=1
    fi
}

for input in "$dir"/*.in; do
    expected="${input%.in}.out"
    name="$(basename "$input" .in)"

    check "$name (text)"   "$expected" < <("$prog" < "$input")
    check "$name (binary)" "$expected" < <(python3 "$encoder" < "$input" | "$prog" --binary)
done

exit $failed
