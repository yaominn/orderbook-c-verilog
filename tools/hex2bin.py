#!/usr/bin/env python3
"""
hex2bin.py: turn a hex text file into raw bytes.

Lets binary test inputs be written by hand. Each byte is two hex digits.
Spaces and line breaks are ignored, and '#' starts a comment that runs to
the end of the line.

Usage:
    python3 tools/hex2bin.py < tests/binary_edges.hex | ./orderbook --binary
"""
import sys


def main():
    parts = []
    for line in sys.stdin:
        parts.append(line.split("#", 1)[0])    # drop the comment, keep the hex
    sys.stdout.buffer.write(bytes.fromhex(" ".join(parts)))


if __name__ == "__main__":
    main()
