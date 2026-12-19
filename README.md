# orderbook-c-verilog

A limit order book that rebuilds the best bid and best ask from a stream of order messages. It is written in C first, as a reference model, and next in Verilog for an FPGA. Both versions read the same input, so the hardware can be checked against the C output line by line.

Trading firms rebuild order books like this from exchange market data feeds, and the fastest do it in FPGA hardware. This project is a small version of that pipeline, built from the data structures up.

**Status:** the C version is complete for text and binary input. It passes 15 hand-written test runs and 200,000 random messages checked against a second implementation. The Verilog version (parser and book) passes the same hand-written tests and 200,000 random messages checked against the same second implementation, and builds for a Lattice ECP5 FPGA at 28.56 MHz. The [performance comparison](#performance-c-against-the-fpga) times both.

## Build and run

Needs `clang`, `make` and `python3`. Run these from the `c/` folder.

```bash
make                                    # build (warnings and sanitizers on)
./orderbook < ../tests/basic.in         # run on a text file
make test                               # run every test, in text and binary mode
make fuzz                               # random testing against a second implementation
make bench                              # time the book on 1,000,000 random messages
make clean                              # delete the build
```

To run on binary input, encode a text file first:

```bash
python3 ../tools/encode.py < ../tests/basic.in | ./orderbook --binary
```

To print each decoded binary message instead of the book (the reference output for the Verilog parser):

```bash
python3 ../tools/encode.py < ../tests/basic.in | ./orderbook --decode
```

```
A 1 B 10000 300
A 2 S 10005 200
A 3 B 10000 100
A 4 B 10002 50
X 4
E 1 300
```

Each line is one message: `A id side price qty`, `X id`, `E id qty`, or `INVALID`.

## Input

Three message types, one per line in text mode:

| Message | Text format | Meaning |
| --- | --- | --- |
| ADD | `ADD <id> <BUY or SELL> <price> <qty>` | A new order joins the back of the queue at its price |
| CANCEL | `CANCEL <id>` | The order leaves the book |
| EXECUTE | `EXECUTE <id> <qty>` | Some or all of the order's shares traded |

Prices are whole numbers of cents: `10005` means $100.05.

### Binary format (`--binary`)

Every message starts with a length byte that counts the bytes after it. Numbers are big-endian (most significant byte first). `tools/encode.py` turns text messages into this format.

| Message | Bytes |
| --- | --- |
| ADD | `[10] 'A' id side price(4) qty(3)`, side is `'B'` or `'S'` |
| CANCEL | `[2] 'X' id` |
| EXECUTE | `[5] 'E' id qty(3)` |

For example, `ADD 1 BUY 10000 300` becomes these 11 bytes:

```
0a 41 01 42 00 00 27 10 00 01 2c
len 'A' id 'B' price=10000 qty=300
```

The length byte lets the reader skip a message it can't use and stay lined up with the next one. The encoder writes `[1] '?'` for a text line it can't encode, so both modes produce the same number of output lines.

## Output

After every message, one line:

```
bid_price bid_qty ask_price ask_qty
```

`bid_qty` is the total shares waiting at the best bid price. A side with no orders prints `0 0`.

| Input | Output |
| --- | --- |
| `ADD 1 BUY 10000 300` | `10000 300 0 0` |
| `ADD 2 SELL 10005 200` | `10000 300 10005 200` |
| `ADD 3 BUY 10000 100` | `10000 400 10005 200` |
| `ADD 4 BUY 10002 50` | `10002 50 10005 200` |
| `CANCEL 4` | `10000 400 10005 200` |
| `EXECUTE 1 300` | `10000 100 10005 200` |

An invalid or unknown message leaves the book unchanged but still prints a line, so output line N always matches message N. In text mode, blank lines are skipped.

This program mirrors the book a trading firm keeps from an exchange feed. It is not a matching engine: the exchange has already matched any crossing orders before publishing them.

## Design

```
input ──► read_text_message   ─┐
                               ├──► message struct ──► apply_message ──► book ──► print_bbo
input ──► read_binary_message ─┘
```

Both readers fill the same `message` struct, so the book code doesn't know which format a message came from.

The book uses three structures:

- **ID table** `order *orders[256]`: finds any order by its ID in one step. IDs are limited to 0 to 255, so the ID is the array index.
- **Price levels**: a sorted doubly linked list per side, best price first (bids highest first, asks lowest first). Each level keeps a running total of its shares. The best bid and ask are always the first level of each list.
- **Order queues**: each level holds a doubly linked list of its orders in arrival order, which gives price-time priority. Each order points back to its level.

The lists are doubly linked so that a cancel can remove an order from the middle of a queue in a fixed number of steps: the order already knows both of its neighbours.

| Operation | Cost | Why |
| --- | --- | --- |
| ADD | grows with the number of price levels | Walks the sorted level list to find its price, then appends at the tail |
| CANCEL | fixed | ID table lookup, unlink, remove the level if it is now empty |
| EXECUTE | fixed | ID table lookup, then reduce the quantity or remove the order |
| Print best bid/ask | fixed | The best level is first in each list |

Prices are integers, not floats, so equal prices always compare equal. Integers are also cheap in hardware.

## Limits

These limits are shared with the hardware version, which uses fixed-size memories. A message that breaks one is ignored.

| Field | Allowed range | Hardware meaning |
| --- | --- | --- |
| Order ID | 0 to 255 | 8-bit address into the order table |
| Price | 1 to 4,294,967,295 | 32-bit unsigned |
| Quantity | 1 to 8,388,607 | 23 bits |

A level's total can't overflow: 256 orders × 8,388,607 shares fits in an `int`, which a `_Static_assert` checks at compile time.

Other decisions:

- An EXECUTE for more shares than the order has counts as a full fill.
- In text mode, extra words after the last field are ignored.

## Testing

There are two kinds of test: hand-written tests for known edge cases, and random tests for the combinations nobody thinks to write down.

### Hand-written tests: `make test`

Each test is an input file and its expected output, worked out by hand rather than copied from the program. `make test` runs every `tests/NAME.in` twice, once as text and once encoded to binary, and compares both outputs with `tests/NAME.out`.

| Test | What it covers |
| --- | --- |
| `basic` | The example run above |
| `edge_cases` | Partial fills, cancelling from the middle of a queue, removing levels, an empty side |
| `id_limits` | IDs 0 and 255, rejected IDs 256 and -1, duplicate IDs, reusing a freed ID |
| `level_order` | New levels at the front, middle and end of both sides, then removing them in order |
| `execute` | Partial, exact and oversized fills, fills away from the best price, invalid executes |
| `invalid_input` | Malformed messages, values one past each limit, the largest allowed values, blank lines |
| `long_words` | Fields longer than 31 characters, which must be read whole and not split into two fields |
| `binary_edges` | Binary only: wrong length bytes, a zero length, an unknown type, a message cut off at the end, prices with the top bit set |

Binary-only cases can't come from a text file, so `binary_edges` is written as hex in `tests/binary_edges.hex` (two hex digits per byte, `#` for comments) and turned into bytes by `tools/hex2bin.py`.

### Random differential testing: `make fuzz`

`make fuzz` checks the program against a second, deliberately simple order book on random input:

1. `tools/random_messages.py` writes random messages. Prices stay in a narrow band so queues build up, bids stay below asks as in a real feed, and cancels and executes mostly target orders that exist. The same seed always gives the same messages, so any failure can be repeated.
2. `tools/reference.py` is the second order book: no linked lists, just a dictionary of orders, with the best price found by checking every order. It is slow, but simple enough to trust, and it matches every hand-written test.
3. `tools/fuzz.sh` runs both on the same messages, in text and binary mode, and stops at the first line where they differ.

It runs 100 seeds of 2,000 messages each. As a check that it finds real bugs, one pointer update was deleted from `find_or_create_level` in a copy of the code. All the hand-written tests still passed, but `make fuzz` failed on the first seed, with AddressSanitizer reporting a use-after-free.

The program is built with AddressSanitizer and UndefinedBehaviorSanitizer, set to stop at the first error (`-fno-sanitize-recover=all`), so memory errors and undefined behaviour make a test fail even when the output happens to look right.

## Verilog parser (`hw/parser.v`)

The parser is the hardware version of `read_binary_message`. It takes the binary messages one byte per clock cycle and decodes them into fields.

```
in[7:0] ──► [ parser ] ──► msg_valid / msg_invalid   (1 for one cycle when a message ends)
                      ──► msg_type, msg_id, msg_side, msg_price, msg_qty
```

The state machine has two states:

- **LEN** reads a message's length byte, saves it, and resets a position counter.
- **BODY** counts through the next `len` bytes. Each byte goes into its field by position (position 0 is the type, 1 is the ID, and so on), the same layout as `b[]` in the C reader. Multi-byte fields are shifted in a byte at a time, most significant first.

On the last byte the parser checks the message with the same rules as the C reader and pulses `msg_valid` or `msg_invalid` for one cycle. A length byte of 0 pulses `msg_invalid` straight away. Because every message starts with its length, the parser stays lined up with the next message even after an unknown or malformed one, so it needs no error-recovery state.

A message takes `len + 1` clock cycles: one for the length byte and one per byte after it. An ADD takes 11 cycles, an EXECUTE 6 and a CANCEL 3.

The counting is done by the position counter rather than by one state per byte, so the state machine stays at two states however long a message is.

### Testing the parser

`hw/tb_parser.v` reads a binary file, feeds it into the parser one byte per clock, and writes one line per message in the same format as `orderbook --decode`. Run from the top folder (needs [Icarus Verilog](https://steveicarus.github.io/iverilog/)):

```bash
mkdir -p hw/out
iverilog -g2012 -o hw/sim hw/tb_parser.v hw/parser.v
vvp -n hw/sim +in=data/edge_cases.bin +out=hw/out/edge_cases.txt
diff data/edge_cases.decode hw/out/edge_cases.txt && echo MATCH
```

`data/` holds three inputs, each with the C decoder's output beside it:

| File | What it covers |
| --- | --- |
| `edge_cases` | Ordinary ADD, CANCEL and EXECUTE messages |
| `binary_edges` | Wrong lengths, a zero length, an unknown type, a message cut off at the end of the file |
| `random_1000` | 1,000 random messages |

The parser's output matches the C decoder on all three. If the file ends in the middle of a message, the testbench prints `INVALID`, as the C reader does.

The simulation also writes `hw/parser.vcd`, which can be opened in GTKWave or [Surfer](https://surfer-project.org) to see the state, position counter and fields change clock by clock.

## Verilog order book (`hw/book.v`, `hw/level_array.v`)

The book is the hardware version of `apply_message` and `print_bbo`. `hw/top.v` connects it to the parser, so the whole design takes bytes in and puts the best bid and ask on its outputs:

```
in[7:0] ──► parser ──msg_*──► book ──► bbo_valid, bid_price, bid_qty, ask_price, ask_qty
                               ├─ order table (256 entries)
                               ├─ level_array: bids
                               └─ level_array: asks
```

### What the hardware keeps

The output only depends on the best price on each side and the total shares at that price. The order of the queue inside a level never shows up in it, so the hardware keeps no queues. It keeps two things:

- **Order table:** 256 entries indexed by ID, each holding `valid`, side, price and quantity. CANCEL and EXECUTE only carry an ID, so this is where their side and price come from.
- **Two level arrays**, one per side: a sorted list of `{price, total}` with the best price always in slot 0. The best bid and ask are slot 0 of each array.

### Every message is one add or one subtract

After the order table lookup, each valid message becomes a single operation on one level array:

| Message | Check | Level operation | Order table |
| --- | --- | --- | --- |
| ADD id side price qty | ID not in use | add `qty` at `price` | store the order |
| CANCEL id | ID in use | subtract the order's quantity at its price | clear the entry |
| EXECUTE id qty | ID in use | subtract `min(qty, order's quantity)` at its price | clear the entry, or reduce its quantity |

These are the same rules as `add_order`, `cancel_order` and `execute_order` in the C version, including "an EXECUTE for more shares than the order has counts as a full fill".

### The level array

Every slot compares itself with the incoming price at the same time:

- `ahead[i]`: slot `i` holds a better price (higher for bids, lower for asks)
- `match[i]`: slot `i` holds this exact price
- `zero[i]`: slot `i` matches and the subtract would leave it with 0 shares

Because the slots are sorted and filled from slot 0, `ahead` always reads as ones followed by zeros, and the first 0 is where the price belongs. Each slot then picks its next value from its own bits and its neighbour's, with no search:

| Operation | Slot `i` becomes |
| --- | --- |
| Add, price already has a level | the matching slot adds the shares; others keep |
| Add, new price | slots ahead keep; the first slot not ahead takes the new level; every slot after it takes the slot above it (shift down) |
| Subtract, level keeps some shares | the matching slot subtracts; others keep |
| Subtract, level reaches 0 shares | slots ahead keep; the matching slot and every slot after it take the slot below (shift up); the last slot empties |

For example, adding a bid at 10001 to bids at 10005, 10002 and 10000:

```
slot       0          1          2          3          4
ahead      1          1          0          0          0
action    keep       keep       new      take 2     take 3
after   10005:100  10002:50   10001:70  10000:300      -
```

Every order has at least 1 share, so a level with 0 shares has no orders and can be removed. A level's total needs 31 bits: 256 orders × 8,388,607 shares = 2³¹ − 2⁸.

### Timing

The book updates on the same clock edge that sees the parser's `msg_valid`, while the parser's fields are still valid. The new best bid and ask are on the outputs one cycle after a message's last byte. `bbo_valid` pulses for every message, including invalid and ignored ones, so output line N always matches message N, as in the C version.

The shortest message (CANCEL) takes 3 cycles to arrive, so the book always finishes before the next message is decoded and needs no queue in front of it.

### Limits

Each level array keeps `N_LEVELS` = 32 price levels per side, a parameter of `book.v`. The random tests never use more than 21 levels on a side. If an ADD would need a 33rd level, the worst of the 33 prices is dropped and the sticky `overflow` output goes high; the testbench reports it. The C version has no such limit.

### Testing the book

From the top folder (needs Icarus Verilog):

```bash
bash tests/run_hw_tests.sh       # every tests/*.in and *.hex, plus the overflow flag
bash tools/fuzz_hw.sh            # 100 random seeds of 2,000 messages against reference.py
```

`hw/tb_book.v` feeds a binary file into `top.v` one byte per clock and writes one line per message, in the same format as the C program. Both scripts compare that output with the same expected results as the C tests: the `.out` files and `tools/reference.py`. The book passes all 8 hand-written tests and 100 random seeds of 2,000 messages each.

`hw/tb_level_array.v` tests one level array by itself, printing every slot after each insert and delete:

```bash
iverilog -g2012 -o hw/sim hw/tb_level_array.v hw/level_array.v && vvp -n hw/sim
```

## Performance: C against the FPGA

Both versions are timed from a message's bytes being available to the new best bid and ask being ready. Neither includes a network: the C timing leaves out the operating system's network stack, and the FPGA timing leaves out the Ethernet hardware in front of the parser.

### How each side is measured

**C:** `make bench` (in `c/`) builds `bench.c` with `-O2` and no sanitizers, then runs it on 1,000,000 random messages. It times two things:

- **book only:** messages decoded in advance; times `apply_message` plus reading the best bid and ask
- **decode + book:** also reads the bytes through `read_binary_message`

Each is a full pass over the input, repeated 7 times; the median pass is reported. Book-only is also timed in blocks of 100 messages, to show how much the time varies. Printing is left out: it costs far more than the book.

**FPGA:** two numbers, multiplied together.

- **Cycles per message**, from simulation. `hw/tb_latency.v` sends one message of each type and counts clock edges from the one that reads the length byte to the one that updates the outputs.
- **Clock speed**, from synthesis and place-and-route for a Lattice ECP5-85k (CABGA381), with the open-source Yosys and nextpnr tools.

```bash
# cycles per message
iverilog -g2012 -o hw/sim hw/tb_latency.v hw/top.v hw/book.v hw/level_array.v hw/parser.v && vvp -n hw/sim

# clock speed and size (place-and-route takes about 25 minutes)
mkdir -p hw/out
yosys -p "read_verilog hw/top.v hw/book.v hw/level_array.v hw/parser.v; synth_ecp5 -top top -json hw/out/top.json"
nextpnr-ecp5 --85k --package CABGA381 --json hw/out/top.json --freq 100 --timing-allow-fail
```

### Results

FPGA: 28.56 MHz maximum clock (35.0 ns per cycle). It uses 44,350 of 83,640 logic cells (53%) and 4,520 flip-flops (5%).

| Message | Bytes | FPGA cycles | FPGA time |
| --- | --- | --- | --- |
| ADD | 11 | 12 | 420 ns |
| EXECUTE | 6 | 7 | 245 ns |
| CANCEL | 3 | 4 | 140 ns |

A message takes one cycle per byte to arrive, plus one cycle for the book. The book itself is always exactly 1 cycle.

C, on an Intel Xeon at 2.1 GHz (a shared cloud machine; three runs):

| Measure | C | FPGA |
| --- | --- | --- |
| Book update only | 21–26 ns per message | 35 ns (1 cycle) |
| Spread of book update, p99 / p99.9 / worst 100-message block | 26–34 / 147–240 / 400–1,700 ns per message | none: always 1 cycle |
| Decode + book, average over the random mix | 34–44 ns per message | 271 ns (7.75 bytes × 35 ns) |
| Messages per second, decode + book | about 23–29 million | about 3.7 million |

### What this shows

On this design, **the C version is faster on average**, and the FPGA's advantage is only that its timing never varies. Two things hold the FPGA back:

1. **The parser reads one byte per clock.** An 11-byte ADD needs 11 cycles just to arrive, so input speed, not the book, sets the throughput. Real feed handlers take 8 bytes per clock from the Ethernet hardware.
2. **The book does too much in one clock cycle.** The slowest path runs from the order table read, through all 32 bid slots' price comparisons and the choice of each slot's next value, into a level total. That path takes 35 ns, and 27 ns of it is wire delay: the incoming price and quantity have to reach 64 slots spread across the chip.

The C version's average is good because the book is small: at most 256 orders, which fit in the processor's cache. Its slow blocks (up to 1.7 µs) are the variation that matters in trading, since a firm cares about its worst-case reaction time, not just the average.

### Next steps

- **Pipeline the book:** register the result of the order table lookup, then update the level array on the next cycle. Messages arrive at least 3 cycles apart, so a second stage adds 1 cycle of latency without any hazard between messages. That should raise the clock speed well above 28.56 MHz.
- **Widen the parser** to take several bytes per clock, so input stops being the limit.
- **Shrink `N_LEVELS`:** fewer slots means shorter wires and a faster clock, at the cost of book depth.

## Repository layout

```
c/orderbook.c             the order book, both readers, and main
c/bench.c                 times the C book, for the performance comparison
c/Makefile                build, test, fuzz, bench and clean
tools/encode.py           text messages to binary
tools/hex2bin.py          hex text to binary, for hand-written binary tests
tools/random_messages.py  random messages for make fuzz
tools/reference.py        the simple second order book for make fuzz
tools/fuzz.sh             runs the random differential tests
tools/fuzz_hw.sh          the same random tests for the Verilog book
tests/                    test inputs (.in, .hex), expected outputs (.out), run_tests.sh, run_hw_tests.sh
hw/parser.v               Verilog parser for the binary messages
hw/tb_parser.v            its testbench: output must match orderbook --decode
hw/level_array.v          one side of the book: sorted price levels, best in slot 0
hw/book.v                 order table and the two level arrays
hw/top.v                  parser and book connected: bytes in, best bid and ask out
hw/tb_level_array.v       prints a level array's slots after each insert and delete
hw/tb_book.v              testbench for top.v: output must match the C program
hw/tb_latency.v           counts clock cycles per message type
data/                     sample binary inputs (.bin) and the C decoder's output (.decode)
```

## Roadmap

- [x] C order book with text input
- [x] Binary message format, encoder and decoder
- [x] Tests in both modes with `make test`
- [x] Binary-only edge tests (wrong lengths, truncated messages)
- [x] Random differential testing against a simple second implementation
- [x] `--decode` mode: prints each decoded binary message, as the reference for the Verilog parser
- [x] Verilog parser for the binary messages, checked against `--decode`
<<<<<<< Updated upstream
- [x] Verilog top-of-book logic
- [ ] Performance comparison: C against the FPGA
=======
- [x] Verilog top-of-book logic, checked against the same tests as the C version
- [x] Performance comparison: C against the FPGA
git pull --rebase --autostash
git apply orderbook-performance.patch
git status
>>>>>>> Stashed changes
