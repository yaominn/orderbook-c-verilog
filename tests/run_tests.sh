#!/bin/bash
# Runs every tests/*.in through the program and compares with the matching .out
# Usage: bash run_tests.sh path/to/program

prog="$1"
dir="$(dirname "$0")"
failed=0

for input in "$dir"/*.in; do
    expected="${input%.in}.out"
    name="$(basename "$input" .in)"

    if result=$("$prog" < "$input" | diff - "$expected"); then
        echo "PASS  $name"
    else
        echo "FAIL  $name"
        echo "$result"
        failed=1
    fi
done

exit $failed
