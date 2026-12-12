#!/usr/bin/env python3
"""
random_messages.py: write random order messages in the text format.

The messages are chosen to hit the interesting cases often: prices are kept
in a narrow band so orders share levels and queues build up, and cancels and
executes mostly name orders that are really in the book. Some messages are
deliberately ignored by the book (a duplicate ID, an unknown ID, a quantity
of 0) so those paths get tested too.

The same seed always gives the same messages, so a failure can be repeated.

Usage:
    python3 tools/random_messages.py SEED COUNT > random.in
"""
import random
import sys

MAX_QTY = 2**23 - 1


def main():
    seed, count = int(sys.argv[1]), int(sys.argv[2])
    rng = random.Random(seed)
    live = {}   # order id -> qty left, as far as the generator knows

    for _ in range(count):
        roll = rng.random()

        if roll < 0.5 or not live:
            # ADD: usually a free ID; sometimes one in use, which must be ignored
            if live and rng.random() < 0.05:
                order_id = rng.choice(list(live))
            else:
                order_id = rng.randrange(256)
            side = rng.choice(["BUY", "SELL"])
            # bids below 10001 and asks above 10000, so the book never crosses,
            # as in a real feed where the exchange has already matched them
            price = rng.randint(9980, 10000) if side == "BUY" else rng.randint(10001, 10020)
            qty = MAX_QTY if rng.random() < 0.01 else rng.randint(1, 500)
            print(f"ADD {order_id} {side} {price} {qty}")
            if order_id not in live:
                live[order_id] = qty

        elif roll < 0.75:
            # CANCEL: usually a live order; sometimes any ID at all
            if rng.random() < 0.9:
                order_id = rng.choice(list(live))
            else:
                order_id = rng.randrange(256)
            print(f"CANCEL {order_id}")
            live.pop(order_id, None)

        else:
            # EXECUTE: a live order, for part of it, all of it, or more than it has
            order_id = rng.choice(list(live))
            left = live[order_id]
            kind = rng.random()
            if kind < 0.5:
                qty = rng.randint(1, left)                # partial or exact fill
            elif kind < 0.9:
                qty = left + rng.randint(0, 100)          # full fill, sometimes too many
            else:
                qty = 0                                   # invalid: ignored
            print(f"EXECUTE {order_id} {qty}")
            if qty >= left:
                del live[order_id]
            elif qty > 0:
                live[order_id] = left - qty


if __name__ == "__main__":
    main()
