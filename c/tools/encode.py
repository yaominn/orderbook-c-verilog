#!/usr/bin/env python3
"""
encode.py: turn text order messages into the binary message format.

Stands in for the exchange. It reads text messages (one per line, the same
format orderbook.c reads) and writes the binary messages a feed would send.

Usage:
    python3 tools/encode.py < tests/execute.in > tests/execute.bin

Binary format. Every message starts with a length byte that counts the bytes
after it. Multi-byte numbers are big-endian (most significant byte first).

    ADD      [10] 'A' id side price(4 bytes) qty(3 bytes)    side is 'B' or 'S'
    CANCEL   [2]  'X' id
    EXECUTE  [5]  'E' id qty(3 bytes)
    BAD      [1]  '?'  
"""
import re
import sys

MAX_LINE = 256                      
NUMBER = re.compile(r"[+-]?[0-9]+")  
SIDES = {"BUY": b"B", "SELL": b"S"}
BAD = bytes([1]) + b"?"


def number(word, num_bytes):
    """Return word as an int that fits in num_bytes bytes, or None if it doesn't."""
    if not NUMBER.fullmatch(word):
        return None
    value = int(word)
    if value < 0 or value >= 2 ** (8 * num_bytes):
        return None
    return value


def encode_words(words):
    """Return the binary message for one line's words, or None if it can't be encoded."""
    kind = words[0]

    if kind == "ADD" and len(words) >= 5:
        order_id = number(words[1], 1)
        side = SIDES.get(words[2])
        price = number(words[3], 4)
        qty = number(words[4], 3)
        if None in (order_id, side, price, qty):
            return None
        body = (b"A" + order_id.to_bytes(1, "big") + side
                + price.to_bytes(4, "big") + qty.to_bytes(3, "big"))

    elif kind == "CANCEL" and len(words) >= 2:
        order_id = number(words[1], 1)
        if order_id is None:
            return None
        body = b"X" + order_id.to_bytes(1, "big")

    elif kind == "EXECUTE" and len(words) >= 3:
        order_id = number(words[1], 1)
        qty = number(words[2], 3)
        if None in (order_id, qty):
            return None
        body = b"E" + order_id.to_bytes(1, "big") + qty.to_bytes(3, "big")

    else:
        return None

    return bytes([len(body)]) + body  


def main():
    out = sys.stdout.buffer          
    for line in sys.stdin:
        words = line.split()
        if not words:
            continue   

        message = None
        if len(line.rstrip("\n")) < MAX_LINE - 1:
            message = encode_words(words)
        out.write(message if message is not None else BAD)


if __name__ == "__main__":
    main()