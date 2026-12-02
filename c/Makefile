CC = clang
CFLAGS = -std=c11 -Wall -Wextra -g -fsanitize=address,undefined

orderbook: orderbook.c
	$(CC) $(CFLAGS) -o orderbook orderbook.c

clean:
	rm -f orderbook