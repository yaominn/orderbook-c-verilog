#!/usr/bin/env python3
"""
reference.py: a deliberately simple second order book.

Reads the same text messages as orderbook.c and prints the same output
lines, but with no linked lists: just a dictionary of orders, and the best
price is found by looking at every order. It is slow, but simple enough to
trust, so it can check orderbook.c on thousands of random messages.

Usage:
    python3 tools/reference.py < tests/basic.in
"""
import re
import sys

MAX_ORDERS = 256
MAX_PRICE = 2**32 - 1
MAX_QTY = 2**23 - 1
MAX_LINE = 256
NUMBER = re.compile(r"[+-]?[0-9]+")   # what strtoll in orderbook.c accepts

orders = {}   # order id -> [side, price, qty]


def number(word, low, high):
    """Return word as an int if it is a whole number in [low, high], else None."""
    if not NUMBER.fullmatch(word):
        return None
    value = int(word)
    return value if low <= value <= high else None


def apply(words):
    """Apply one message to the book. Invalid messages change nothing."""
    kind = words[0]

    if kind == "ADD" and len(words) >= 5:
        order_id = number(words[1], 0, MAX_ORDERS - 1)
        side = {"BUY": "B", "SELL": "S"}.get(words[2])
        price = number(words[3], 1, MAX_PRICE)
        qty = number(words[4], 1, MAX_QTY)
        if None not in (order_id, side, price, qty) and order_id not in orders:
            orders[order_id] = [side, price, qty]

    elif kind == "CANCEL" and len(words) >= 2:
        order_id = number(words[1], 0, MAX_ORDERS - 1)
        orders.pop(order_id, None)          # does nothing if it isn't there

    elif kind == "EXECUTE" and len(words) >= 3:
        order_id = number(words[1], 0, MAX_ORDERS - 1)
        qty = number(words[2], 1, MAX_QTY)
        if order_id in orders and qty is not None:
            if qty >= orders[order_id][2]:
                del orders[order_id]        # fully filled
            else:
                orders[order_id][2] -= qty  # partly filled


def best(side):
    """'price total' for the best price on one side, or '0 0' if it is empty."""
    prices = [price for s, price, qty in orders.values() if s == side]
    if not prices:
        return "0 0"
    top = max(prices) if side == "B" else min(prices)
    total = sum(qty for s, price, qty in orders.values() if s == side and price == top)
    return f"{top} {total}"


def main():
    for line in sys.stdin:
        words = line.split()
        if not words:
            continue                        # blank line: no output
        if len(line.rstrip("\n")) < MAX_LINE - 1:
            apply(words)                    # too-long lines are invalid
        print(best("B"), best("S"))


if __name__ == "__main__":
    main()
