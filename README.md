# orderbook-c-verilog

A limit order book built twice: once in C, and once in Verilog as hardware for an FPGA. Both versions read the same stream of order messages, are checked against the same tests, and are timed against each other.

## What this project is

A stock exchange keeps a list of everyone who wants to buy or sell, and at what price. That list is the **order book**. Buyers' offers are **bids** and sellers' offers are **asks**. The two numbers traders watch most are the **best bid** (the highest price anyone will pay) and the **best ask** (the lowest price anyone will sell for).

Exchanges publish a stream of messages saying what changed: an order was added, cancelled, or traded. Trading firms read that stream and rebuild the order book themselves, as fast as they can, because every microsecond matters when deciding whether to trade. The fastest firms do this in **FPGAs**: chips whose circuits can be rewired to do one job in hardware.

This project builds a small version of that pipeline from scratch:

```
order messages ──► decode each message ──► update the order book ──► best bid and best ask
```

1. **In C**, as a clear reference version that is easy to test.
2. **In Verilog**, as a hardware circuit that does the same job, checked line by line against the C version.
3. **Timed against each other**, to see where hardware wins and where software does.

## At a glance

| | C version | Hardware version (Verilog) |
| --- | --- | --- |
| What it does | Reads text or binary messages, keeps the full book, prints the best bid and ask after every message | Reads binary messages one byte per clock cycle, puts the best bid and ask on its outputs after every message |
| Tests | 8 hand-written test files, in both text and binary form, plus 200,000 random messages | The same test files, plus 200,000 random messages |
| Checked against | A second, deliberately simple order book written in Python | The same Python order book |
| Speed | 21–26 ns per book update on average, but with occasional slow moments | 35 ns per book update, exactly the same every time, at 28.56 MHz on a Lattice ECP5 FPGA |

## Key terms

| Term | Meaning |
| --- | --- |
| Order | An offer to buy or sell a number of shares at a price |
| Price level | All the orders at one price on one side, and their total shares |
| Best bid / best ask | The best price level on the buy side and on the sell side |
| FPGA | A chip whose logic can be configured to act as a custom circuit |
| Verilog | A language for describing circuits |
| Clock cycle | One tick of the clock that drives a circuit; at 28.56 MHz, one cycle is 35 ns |
| Latency | How long it takes from a message arriving to the new best bid and ask being ready |

## Quick start

The C version needs `clang`, `make` and `python3`. Run these from the `c/` folder:

```bash
make                                    # build (warnings and memory checks on)
./orderbook < ../tests/basic.in         # run on a text file
make test                               # every hand-written test, in text and binary form
make fuzz                               # 200,000 random messages against the Python book
make bench                              # time the book on 1,000,000 random messages
```

The hardware version needs [Icarus Verilog](https://steveicarus.github.io/iverilog/). Run these from the top folder:

```bash
bash tests/run_hw_tests.sh              # every hand-written test
bash tools/fuzz_hw.sh                   # 200,000 random messages against the Python book
```

## Messages

There are three kinds of message:

| Message | Text form | Meaning |
| --- | --- | --- |
| ADD | `ADD <id> <BUY or SELL> <price> <qty>` | A new order joins the book |
| CANCEL | `CANCEL <id>` | The order leaves the book |
| EXECUTE | `EXECUTE <id> <qty>` | Some or all of the order's shares traded |

Prices are whole numbers of cents: `10005` means $100.05.

After every message, the program prints one line:

```
bid_price bid_qty ask_price ask_qty
```

`bid_qty` is the total shares waiting at the best bid price. A side with no orders prints `0 0`.

| Message | Output |
| --- | --- |
| `ADD 1 BUY 10000 300` | `10000 300 0 0` |
| `ADD 2 SELL 10005 200` | `10000 300 10005 200` |
| `ADD 3 BUY 10000 100` | `10000 400 10005 200` |
| `ADD 4 BUY 10002 50` | `10002 50 10005 200` |
| `CANCEL 4` | `10000 400 10005 200` |
| `EXECUTE 1 300` | `10000 100 10005 200` |

An invalid message leaves the book unchanged but still prints a line, so output line N always matches message N.

This mirrors the book a trading firm keeps from an exchange feed. It is not a matching engine: the exchange has already matched buyers with sellers before publishing the messages.

### Binary form

Real exchange feeds are binary, and the hardware reads only this form. Every message starts with a length byte that counts the bytes after it, and numbers are big-endian (most significant byte first). `tools/encode.py` turns text messages into this form.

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

The length byte lets a reader skip a message it can't use and stay lined up with the next one. The encoder writes `[1] '?'` for a text line it can't encode, so text and binary runs print the same number of lines.

```bash
python3 ../tools/encode.py < ../tests/basic.in | ./orderbook --binary   # run on binary input
python3 ../tools/encode.py < ../tests/basic.in | ./orderbook --decode   # print each decoded message
```

`--decode` prints each message as the C reader understood it (`A 1 B 10000 300`, `X 4`, `E 1 300` or `INVALID`). It is the reference for testing the hardware parser.

### Limits

Both versions share these limits, because the hardware uses fixed-size memories. A message that breaks one is ignored.

| Field | Allowed range | In hardware |
| --- | --- | --- |
| Order ID | 0 to 255 | 8-bit address into the order table |
| Price | 1 to 4,294,967,295 | 32 bits |
| Quantity | 1 to 8,388,607 | 23 bits |

An EXECUTE for more shares than the order has counts as a full fill. The hardware also keeps at most 32 price levels on each side (see [Hardware design](#hardware-design)).

## Performance: C against the FPGA

Both versions are timed from a message's bytes being available to the new best bid and ask being ready.

| | C | FPGA |
| --- | --- | --- |
| Book update only | 21–26 ns per message | 35 ns (always exactly 1 clock cycle) |
| Typical vs slowest moments (book update) | p99: 26–34 ns; p99.9: 147–240 ns; slowest 100-message stretch: 400–1,700 ns per message | 35 ns, every time |
| Decode + book update, averaged over a mix of messages | 34–44 ns per message | 271 ns |
| Messages per second, decode + book | about 23–29 million | about 3.7 million |

For the hardware, the time depends only on the message's length:

| Message | Bytes | Clock cycles | Time at 28.56 MHz |
| --- | --- | --- | --- |
| ADD | 11 | 12 | 420 ns |
| EXECUTE | 6 | 7 | 245 ns |
| CANCEL | 3 | 4 | 140 ns |

### What the comparison shows

The two versions make different trade-offs:

- **The C version is faster on average.** The whole book (at most 256 orders) fits in the processor's cache, and a modern processor runs billions of simple steps per second.
- **The hardware is perfectly predictable.** Every book update takes exactly one clock cycle, whatever happened before. The C version's slowest stretches are up to about 60 times slower than its average. In trading, that matters: a firm cares about how long it takes to react in its worst moments, not only on average.

Two things set the hardware's speed:

1. **Reading one byte per clock cycle.** An 11-byte ADD takes 11 cycles just to arrive, so the input sets the throughput, not the book. Commercial designs read 8 bytes or more per cycle straight from the network hardware.
2. **The length of the longest path in one clock cycle.** The slowest path goes from the order table, through all 32 bid price comparisons, into a level's total. It takes 35 ns, and about three-quarters of that is signals travelling along wires, because the incoming price has to reach 64 slots spread across the chip. Splitting that work across two clock cycles (pipelining) is how commercial designs reach much higher clock speeds.

### How each side was measured

**C:** `make bench` builds `c/bench.c` with optimisation on and memory checks off, then runs it on 1,000,000 random messages. It times the book alone (messages decoded in advance) and decoding plus the book, each over 7 full passes, and reports the median pass. The book is also timed in blocks of 100 messages to show how much the time varies. Printing is left out because it costs far more than the book. The numbers above come from an Intel Xeon at 2.1 GHz (a shared cloud machine, three runs).

**FPGA:** clock cycles per message come from simulation: `hw/tb_latency.v` sends one message of each type and counts cycles. The clock speed comes from building the design for a Lattice ECP5-85k with the open-source Yosys and nextpnr tools. The design uses 53% of the chip's logic and 5% of its flip-flops.

```bash
# cycles per message
iverilog -g2012 -o hw/sim hw/tb_latency.v hw/top.v hw/book.v hw/level_array.v hw/parser.v && vvp -n hw/sim

# clock speed and size (place-and-route takes about 25 minutes)
mkdir -p hw/out
yosys -p "read_verilog hw/top.v hw/book.v hw/level_array.v hw/parser.v; synth_ecp5 -top top -json hw/out/top.json"
nextpnr-ecp5 --85k --package CABGA381 --json hw/out/top.json --freq 100 --timing-allow-fail
```

Neither measurement includes a network. A C program in a real system would also wait for the operating system to deliver each network packet, which typically takes microseconds; an FPGA reads the network directly.

## C design

```
input ──► read_text_message   ─┐
                               ├──► message ──► apply_message ──► book ──► print_bbo
input ──► read_binary_message ─┘
```

Both readers fill the same `message` struct, so the book doesn't know which form a message came from.

The book uses three structures:

- **ID table** `order *orders[256]`: finds any order by its ID in one step, since the ID is the array index.
- **Price levels**: a sorted doubly linked list per side, best price first. Each level keeps a running total of its shares, so the best bid and ask are always the first level of each list.
- **Order queues**: each level holds its orders in arrival order, in a doubly linked list. Each order points back to its level.

The lists are doubly linked so that a cancel can remove an order from the middle of a queue in a fixed number of steps.

| Operation | Cost | Why |
| --- | --- | --- |
| ADD | grows with the number of price levels | walks the sorted level list to find its price |
| CANCEL | fixed | ID lookup, unlink, remove the level if it is now empty |
| EXECUTE | fixed | ID lookup, then reduce the quantity or remove the order |
| Best bid and ask | fixed | the best level is first in each list |

Prices are whole numbers, not floating point, so equal prices always compare equal, and they are cheap in hardware. A level's total can't overflow: 256 orders × 8,388,607 shares fits in an `int`, which the code checks at compile time.

## Hardware design

The hardware does the same job in two blocks. `hw/top.v` connects them, so the whole design takes bytes in and puts the best bid and ask on its outputs:

```
bytes in ──► parser ──► book ──► best bid, best ask
                         ├─ order table (256 entries)
                         ├─ bid price levels
                         └─ ask price levels
```

### Parser (`hw/parser.v`)

The parser is the hardware version of `read_binary_message`. It takes one byte per clock cycle and is a two-state machine:

- **LEN** reads a message's length byte and resets a position counter.
- **BODY** counts through the next `len` bytes, storing each byte into its field by position (0 is the type, 1 is the ID, and so on). Multi-byte fields are shifted in a byte at a time.

On the last byte it checks the message with the same rules as the C reader and signals `msg_valid` or `msg_invalid` for one cycle. Because every message starts with its length, the parser stays lined up even after a bad message, with no extra error-recovery logic.

### Book (`hw/book.v`, `hw/level_array.v`)

The output only depends on the best price on each side and the total shares there. The order of the queue inside a level never shows up in it, so the hardware keeps no queues, just two things:

- **Order table:** 256 entries indexed by ID, each holding whether it is in use, its side, price and quantity. CANCEL and EXECUTE only carry an ID, so this is where their side and price come from.
- **Two level arrays**, one per side: a sorted list of `{price, total}` with the best price always in slot 0.

After the order table lookup, every message becomes a single add or subtract on one price level:

| Message | Check | Price level change | Order table change |
| --- | --- | --- | --- |
| ADD | ID not in use | add the shares at the price | store the order |
| CANCEL | ID in use | subtract the order's shares at its price | clear the entry |
| EXECUTE | ID in use | subtract the traded shares (at most the order's) at its price | clear the entry, or reduce its quantity |

### How the level array stays sorted in one cycle

Software would search the list for the right place. The hardware instead has every slot compare itself with the incoming price **at the same time**:

- `ahead[i]`: slot `i` holds a better price (higher for bids, lower for asks)
- `match[i]`: slot `i` holds this exact price
- `zero[i]`: slot `i` matches and the subtract would leave it with 0 shares

Because the slots are sorted, `ahead` always reads as ones followed by zeros, and the first 0 is where the new price belongs. Each slot then picks its next value by looking only at itself and its neighbours:

| Operation | What happens |
| --- | --- |
| Add to an existing price | the matching slot adds the shares |
| Add a new price | slots ahead keep their value; the first slot not ahead takes the new price; every slot after it shifts down one |
| Subtract, shares left over | the matching slot subtracts |
| Subtract, level now empty | the matching slot and every slot after it shift up one; the last slot empties |

For example, adding a bid at 10001 to bids at 10005, 10002 and 10000:

```
slot       0          1          2          3          4
ahead      1          1          0          0          0
action    keep       keep       new      take 2     take 3
after   10005:100  10002:50   10001:70  10000:300      -
```

Every order has at least 1 share, so a level with 0 shares has no orders left and is removed.

The book updates on the clock edge right after the parser finishes a message, so the new best bid and ask are ready one cycle after a message's last byte. It signals `bbo_valid` for every message, including ignored ones, so output line N always matches message N. The shortest message takes 3 cycles to arrive, so the book is always finished before the next one.

Each side keeps up to 32 price levels (`N_LEVELS` in `book.v`). The random tests never use more than 21. If a 33rd level ever arrives, the worst price is dropped and the `overflow` output goes high.

## Testing

Every test is run on both versions. There are two kinds: hand-written tests for known tricky cases, and random tests for the combinations nobody thinks to write down.

### Hand-written tests

Each test is an input file and its expected output, worked out by hand rather than copied from the program. The C version runs each one twice, as text and as binary (`make test`); the hardware runs the binary form (`bash tests/run_hw_tests.sh`).

| Test | What it covers |
| --- | --- |
| `basic` | The example in [Messages](#messages) |
| `edge_cases` | Partial fills, cancelling from the middle of a queue, removing levels, an empty side |
| `id_limits` | IDs 0 and 255, rejected IDs 256 and -1, duplicate IDs, reusing a freed ID |
| `level_order` | New levels at the front, middle and end of both sides, then removing them in order |
| `execute` | Partial, exact and oversized fills, fills away from the best price, invalid executes |
| `invalid_input` | Malformed messages, values one past each limit, the largest allowed values, blank lines |
| `long_words` | Text fields longer than 31 characters |
| `binary_edges` | Binary only: wrong lengths, a zero length, an unknown type, a message cut off at the end, prices with the top bit set |

`binary_edges` is written as hex in `tests/binary_edges.hex` and turned into bytes by `tools/hex2bin.py`. The hardware script also checks that the `overflow` output goes high when a 33rd bid price arrives.

### Random testing

`make fuzz` (C) and `bash tools/fuzz_hw.sh` (hardware) each check 100 runs of 2,000 random messages against a second, deliberately simple order book:

1. `tools/random_messages.py` writes random messages. Prices stay in a narrow band so queues build up, and cancels and executes mostly target orders that exist. The same seed always gives the same messages, so any failure can be repeated.
2. `tools/reference.py` is the second order book: no linked lists, just a dictionary of orders, with the best price found by checking every order. It is slow, but simple enough to trust.
3. The scripts run both on the same messages and stop at the first line where they differ.

As a check that this finds real bugs, one pointer update was deleted from a copy of the C code. All the hand-written tests still passed, but `make fuzz` failed on the first seed.

The C version is built with AddressSanitizer and UndefinedBehaviorSanitizer, so memory errors make a test fail even when the output happens to look right.

### Testing the hardware pieces separately

```bash
# the parser against the C decoder (also try binary_edges and random_1000)
mkdir -p hw/out
iverilog -g2012 -o hw/sim hw/tb_parser.v hw/parser.v
vvp -n hw/sim +in=data/edge_cases.bin +out=hw/out/edge_cases.txt
diff data/edge_cases.decode hw/out/edge_cases.txt && echo MATCH

# one level array, printing every slot after each insert and delete
iverilog -g2012 -o hw/sim hw/tb_level_array.v hw/level_array.v && vvp -n hw/sim
```

Each simulation also writes a `.vcd` waveform file, which can be opened in GTKWave or [Surfer](https://surfer-project.org) to watch the circuit change clock by clock.

## Repository layout

```
c/orderbook.c             the C order book, both readers, and main
c/bench.c                 times the C book for the performance comparison
c/Makefile                build, test, fuzz, bench and clean
hw/parser.v               decodes binary messages, one byte per clock
hw/level_array.v          one side of the book: sorted price levels, best in slot 0
hw/book.v                 order table and the two level arrays
hw/top.v                  parser and book connected: bytes in, best bid and ask out
hw/tb_parser.v            parser testbench: output must match orderbook --decode
hw/tb_level_array.v       level array testbench: prints every slot
hw/tb_book.v              testbench for the whole design: output must match the expected results
hw/tb_latency.v           counts clock cycles per message type
tests/                    test inputs (.in, .hex), expected outputs (.out), run_tests.sh, run_hw_tests.sh
tools/encode.py           text messages to binary
tools/hex2bin.py          hex text to binary, for hand-written binary tests
tools/random_messages.py  random messages for the random tests
tools/reference.py        the simple second order book in Python
tools/fuzz.sh             random tests for the C version
tools/fuzz_hw.sh          random tests for the hardware version
data/                     sample binary inputs and the C decoder's output, for the parser tests
```

## Milestones

- [x] C order book with text input
- [x] Binary message format, encoder and decoder
- [x] Hand-written tests in both text and binary form
- [x] Random testing against a simple second implementation
- [x] Verilog parser, checked against the C decoder
- [x] Verilog order book, checked against the same tests as the C version
- [x] Performance comparison: C against the FPGA
