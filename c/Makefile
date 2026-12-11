.PHONY: test clean

CC = clang
CFLAGS = -std=c11 -Wall -Wextra -g -fsanitize=address,undefined

orderbook: orderbook.c
	$(CC) $(CFLAGS) -o orderbook orderbook.c

test: orderbook
	./orderbook < ../data/test2.txt | diff - ../tests/test2_expected.txt
	@echo "PASS"

clean:
	rm -f orderbook