#!/bin/bash
# fuzz.sh: random differential testing.
# For each seed, writes random messages with random_messages.py, then checks
# that the program prints exactly what reference.py prints, in text mode and
# in binary mode. Stops at the first difference and says how to repeat it.
# Usage: bash fuzz.sh path/to/program [SEEDS] [COUNT]

prog="$1"
seeds="${2:-100}"
count="${3:-2000}"
tools="$(dirname "$0")"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT        # delete the temporary files when the script ends

for seed in $(seq 1 "$seeds"); do
    python3 "$tools/random_messages.py" "$seed" "$count" > "$tmp/in"
    python3 "$tools/reference.py" < "$tmp/in" > "$tmp/expected"

    for mode in text binary; do
        if [ "$mode" = text ]; then
            "$prog" < "$tmp/in" > "$tmp/actual"
        else
            python3 "$tools/encode.py" < "$tmp/in" | "$prog" --binary > "$tmp/actual"
        fi

        if ! cmp -s "$tmp/actual" "$tmp/expected"; then
            echo "FAIL  seed $seed, $mode mode (< is orderbook, > is reference.py)"
            diff "$tmp/actual" "$tmp/expected" | head -6
            echo "Repeat it with:"
            echo "  python3 $tools/random_messages.py $seed $count > random.in"
            exit 1
        fi
    done
done

echo "PASS  $seeds seeds x $count messages, text and binary"
