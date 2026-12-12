.PHONY: test fuzz clean

CC = clang
CFLAGS = -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all

orderbook: orderbook.c
	$(CC) $(CFLAGS) -o orderbook orderbook.c

test: orderbook
	bash ../tests/run_tests.sh ./orderbook

fuzz: orderbook
	bash ../tools/fuzz.sh ./orderbook 100 2000

clean:
	rm -f orderbook