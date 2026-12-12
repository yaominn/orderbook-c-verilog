.PHONY: test clean

CC = clang
CFLAGS = -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all

orderbook: orderbook.c
	$(CC) $(CFLAGS) -o orderbook orderbook.c

test: orderbook
	bash ../tests/run_tests.sh ./orderbook

clean:
	rm -f orderbook