.PHONY: test fuzz bench clean

CC = clang
CFLAGS = -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all
# benchmark build: optimised, no sanitizers (they slow the code down several times)
BENCHFLAGS = -std=gnu11 -O2 -Wall -Wextra
BENCH_MSGS = 1000000

orderbook: orderbook.c
	$(CC) $(CFLAGS) -o orderbook orderbook.c

test: orderbook
	bash ../tests/run_tests.sh ./orderbook

fuzz: orderbook
	bash ../tools/fuzz.sh ./orderbook 100 2000

orderbook_bench: bench.c orderbook.c
	$(CC) $(BENCHFLAGS) -o orderbook_bench bench.c

bench.bin: ../tools/random_messages.py ../tools/encode.py
	python3 ../tools/random_messages.py 1 $(BENCH_MSGS) | python3 ../tools/encode.py > bench.bin

bench: orderbook_bench bench.bin
	./orderbook_bench < bench.bin

clean:
	rm -f orderbook orderbook_bench bench.bin
