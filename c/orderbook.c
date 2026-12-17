// orderbook.c: limit order book
//
// Text input (default): one message per line on stdin, e.g.
//     ADD 1 BUY 10000 300
//     CANCEL 4
//     EXECUTE 1 300
// Binary input (--binary): length-prefixed messages, as written by
// tools/encode.py (see that file for the byte layout).
//
// After every message (every non-blank line in text mode), prints:
//     bid_price bid_qty ask_price ask_qty
// (0 0 for a side with no orders). Prices are integers in cents.
// Invalid or unknown messages leave the book unchanged but still print a
// line, so output line N always matches input message N.
//
// Decode mode (--decode): reads binary input and prints each decoded
// message instead of updating the book, one line per message:
//     A <id> <side> <price> <qty>
//     X <id>
//     E <id> <qty>
//     INVALID
// This is the reference output for the Verilog parser's testbench.

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Fixed limits, shared with the hardware version. A message that breaks any
// of them is invalid and leaves the book unchanged.
//   order ID : 0 .. MAX_ORDERS-1   (fixed-size ID table)
//   price    : 1 .. MAX_PRICE      (32-bit unsigned; 0 means "no orders")
//   quantity : 1 .. MAX_QTY        (23 bits)
#define MAX_ORDERS 256
#define MAX_PRICE  UINT32_MAX
#define MAX_QTY    ((1 << 23) - 1)  // 8,388,607
#define MAX_LINE   256

#define MSG_VALID    1   // m is filled in: apply it
#define MSG_INVALID  0   // bad message: book unchanged, still print a line
#define MSG_END     -1   // no more input

_Static_assert((long long)MAX_ORDERS * MAX_QTY <= INT_MAX,
               "level total could overflow int");
_Static_assert(MAX_LINE == 256,
               "the %255s widths in read_text_message assume MAX_LINE is 256");
_Static_assert(MAX_ORDERS == 256,
               "binary ID is one byte: read_binary_message assumes 0..255 are all valid");

typedef struct order
{
    int id;
    char side;
    int qty;

    struct order *prev;
    struct order *next;
    struct level *level;
} order;

typedef struct level
{
    uint32_t price;
    int total;
    order *head;
    order *tail;
    struct level *prev;
    struct level *next;
} level;

typedef struct
{
    char type;
    int id;
    char side;
    uint32_t price;
    int qty;
} message;


level *bids = NULL;
level *asks = NULL;
order *orders[MAX_ORDERS];

// Helper functions
int parse_num(const char *s, long long min, long long max, long long *out);
int comes_before(char side, uint32_t a, uint32_t b);
level *new_level(uint32_t price);
level *find_or_create_level(char side, uint32_t price);
void remove_order(order *o);
void remove_level(level *L, char side);
void free_side(level *L);

// Message functions
void add_order(int id, char side, uint32_t price, int qty);
void cancel_order(int id);
void execute_order(int id, int qty);
void print_bbo(void); // prints best bid + best ask after each line

//decoder functions 
int read_text_message(message *m);
int read_binary_message(message *m);
void apply_message(const message *m);
void print_message(const message *m); // prints the decoded fields (--decode)

int main(int argc, char *argv[])
{
    // no argument = text input; --binary = binary input;
    // --decode = binary input, print each decoded message instead of the book
    int binary = 0;
    int decode = 0;
    if (argc == 2 && strcmp(argv[1], "--binary") == 0)
    {
        binary = 1;
    }
    else if (argc == 2 && strcmp(argv[1], "--decode") == 0)
    {
        binary = 1;
        decode = 1;
    }
    else if (argc != 1)
    {
        fprintf(stderr, "Usage: %s [--binary | --decode] < input\n", argv[0]);
        return 1;
    }

    message m;
    int result;

    while (1)
    {
        if (binary)
        {
            result = read_binary_message(&m);
        }
        else
        {
            result = read_text_message(&m);
        }

        if (result == MSG_END)
        {
            break;
        }
        if (decode)
        {
            // print what was decoded; don't touch the book
            if (result == MSG_VALID)
            {
                print_message(&m);
            }
            else
            {
                printf("INVALID\n");
            }
            continue;
        }
        if (result == MSG_VALID)
        {
            apply_message(&m);
        }
        print_bbo();
    }

    free_side(bids);
    free_side(asks);
    return 0;
}

int read_text_message(message *m)
{
    char line[MAX_LINE];

    while (1)
    {
        if (fgets(line, sizeof line, stdin) == NULL)
        {
            return MSG_END;
        }

        // line too long for the buffer: skip the rest of it and treat the
        // whole line as invalid, so it isn't read as two messages
        if (strchr(line, '\n') == NULL && !feof(stdin))
        {
            int c;
            while ((c = getchar()) != '\n' && c != EOF)
            {
            }
            return MSG_INVALID;
        }

        char type[10];
        if (sscanf(line, "%9s", type) != 1)
        {
            continue;   // blank line: skip it, print nothing
        }

        // read numbers as text first: %d would silently wrap a huge number
        // into a wrong value, but parse_num rejects it instead.
        // Word buffers are line-sized so no word can be cut short: a cut word
        // would spill into the next field (e.g. a long zero-padded price
        // becoming price + qty).
        char w_id[MAX_LINE], w_price[MAX_LINE], w_qty[MAX_LINE];
        long long id, price, qty;

        if (strcmp(type, "ADD") == 0)
        {
            char side_word[10];
            if (sscanf(line, "%*s %255s %9s %255s %255s", w_id, side_word, w_price, w_qty) == 4
                && parse_num(w_id, 0, MAX_ORDERS - 1, &id)
                && parse_num(w_price, 1, MAX_PRICE, &price)
                && parse_num(w_qty, 1, MAX_QTY, &qty))
            {
                if (strcmp(side_word, "BUY") == 0)
                {
                    m->side = 'B';
                }
                else if (strcmp(side_word, "SELL") == 0)
                {
                    m->side = 'S';
                }
                else
                {
                    return MSG_INVALID;   // side must be exactly BUY or SELL
                }
                m->type = 'A';
                m->id = (int)id;
                m->price = (uint32_t)price;
                m->qty = (int)qty;
                return MSG_VALID;
            }
            return MSG_INVALID;
        }

        if (strcmp(type, "CANCEL") == 0)
        {
            if (sscanf(line, "%*s %255s", w_id) == 1
                && parse_num(w_id, 0, MAX_ORDERS - 1, &id))
            {
                m->type = 'X';
                m->id = (int)id;
                return MSG_VALID;
            }
            return MSG_INVALID;
        }

        if (strcmp(type, "EXECUTE") == 0)
        {
            if (sscanf(line, "%*s %255s %255s", w_id, w_qty) == 2
                && parse_num(w_id, 0, MAX_ORDERS - 1, &id)
                && parse_num(w_qty, 1, MAX_QTY, &qty))
            {
                m->type = 'E';
                m->id = (int)id;
                m->qty = (int)qty;
                return MSG_VALID;
            }
            return MSG_INVALID;
        }

        return MSG_INVALID;   // unknown message type
    }
}

int read_binary_message(message *m)
{
    int len = getchar();
    if (len == EOF)
    {
        return MSG_END;
    }

    // read the whole message first, so a bad one is skipped completely
    unsigned char b[255];
    if (fread(b, 1, len, stdin) != (size_t)len)
    {
        return MSG_INVALID;   // input ended partway through a message
    }
    if (len == 0)
    {
        return MSG_INVALID;   // no type byte
    }

    if (b[0] == 'A' && len == 10)
    {
        // cast to uint32_t before shifting: b[3] << 24 on a plain int
        // overflows when b[3] >= 128, which is undefined behaviour
        uint32_t price = (uint32_t)b[3] << 24 | (uint32_t)b[4] << 16
                       | (uint32_t)b[5] << 8 | b[6];
        int qty = b[7] << 16 | b[8] << 8 | b[9];

        if ((b[2] != 'B' && b[2] != 'S') || price == 0 || qty < 1 || qty > MAX_QTY)
        {
            return MSG_INVALID;
        }
        m->type = 'A';
        m->id = b[1];         // one byte is always 0..255, a valid ID
        m->side = (char)b[2];
        m->price = price;
        m->qty = qty;
        return MSG_VALID;
    }

    if (b[0] == 'X' && len == 2)
    {
        m->type = 'X';
        m->id = b[1];
        return MSG_VALID;
    }

    if (b[0] == 'E' && len == 5)
    {
        int qty = b[2] << 16 | b[3] << 8 | b[4];
        if (qty < 1 || qty > MAX_QTY)
        {
            return MSG_INVALID;
        }
        m->type = 'E';
        m->id = b[1];
        m->qty = qty;
        return MSG_VALID;
    }

    return MSG_INVALID;   // unknown type, or wrong length for its type
}


void apply_message(const message *m)
{
    if (m->type == 'A')
    {
        add_order(m->id, m->side, m->price, m->qty);
    }
    else if (m->type == 'X')
    {
        cancel_order(m->id);
    }
    else if (m->type == 'E')
    {
        execute_order(m->id, m->qty);
    }
}

// Prints one decoded message on one line. Only the fields that the message
// type uses are printed, so leftover values from an earlier message never show.
void print_message(const message *m)
{
    if (m->type == 'A')
    {
        printf("A %d %c %" PRIu32 " %d\n", m->id, m->side, m->price, m->qty);
    }
    else if (m->type == 'X')
    {
        printf("X %d\n", m->id);
    }
    else if (m->type == 'E')
    {
        printf("E %d %d\n", m->id, m->qty);
    }
}

//Converts word s to a number in [min,max]
//Returns 1 and stores it in *out, or 0 if s isn't a valid number in range.
int parse_num(const char *s, long long min, long long max, long long *out)
{
    char *end;
    errno = 0;
    long long v = strtoll(s, &end, 10);
    if (end == s || *end != '\0' || errno == ERANGE || v < min || v > max)
    {
        return 0;
    }
    *out = v;
    return 1;
}

int comes_before(char side, uint32_t a, uint32_t b)
{
    if (side == 'B')
    {
        return a > b;
    }
    return a < b;
}

level *new_level(uint32_t price)
{
    level *L = malloc(sizeof(level));
    if (L == NULL)
    {
        fprintf(stderr, "Out of memory\n");
        exit(1);
    }
    L->price = price;
    L->total = 0;
    L->head = NULL;
    L->tail = NULL;
    L->prev = NULL;
    L->next = NULL;
    return L;
}

level *find_or_create_level(char side, uint32_t price)
{
    level *front;
    if (side == 'B')
    {
        front = bids;
    }
    else
    {
        front = asks;
    }

    if (front == NULL)
    {
        level *L = new_level(price);
        if (side == 'B')
        {
            bids = L;
        }
        else
        {
            asks = L;
        }
        return L;
    }

    if (front->price == price)
    {
        return front;
    }
    if (comes_before(side, price, front->price))
    {
        level *L = new_level(price);
        L->next = front;
        front->prev = L;
        if (side == 'B')
        {
            bids = L;
        }
        else
        {
            asks = L;
        }
        return L;
    }
    for (level *ptr = front; ptr != NULL; ptr = ptr->next)
    {
        if (ptr->next == NULL)
        {
            level *L = new_level(price);
            ptr->next = L;
            L->prev = ptr;
            return L;
        }
        if (ptr->next->price == price)
        {
            return ptr->next;
        }

        if (comes_before(side, price, ptr->next->price))
        {
            level *L = new_level(price);
            L->next = ptr->next;
            L->prev = ptr;
            ptr->next->prev = L;
            ptr->next = L;
            return L;
        }
    }
    return NULL;
}

void add_order(int id, char side, uint32_t price, int qty)
{
    if (id < 0 || id >= MAX_ORDERS || orders[id] != NULL
        || price == 0 || qty <= 0 || qty > MAX_QTY)
    {
        return;
    }
    level *L = find_or_create_level(side, price);

    order *o = malloc(sizeof(order));
    if (o == NULL)
    {
        fprintf(stderr, "Out of memory\n");
        exit(1);
    }
    o->id = id;
    o->side = side;
    o->qty = qty;
    o->level = L;

    o->prev = L->tail;
    o->next = NULL;
    if (L->tail != NULL)
    {
        L->tail->next = o;
    }
    else
    {
        L->head = o;
    }
    L->tail = o;

    L->total += qty;
    orders[id] = o;
}

// Removal functions
void remove_order(order *o)
{
    level *L = o->level;

    if (o->prev != NULL)
    {
        o->prev->next = o->next;
    }
    else
    {
        L->head = o->next;
    }

    if (o->next != NULL)
    {
        o->next->prev = o->prev;
    }
    else
    {
        L->tail = o->prev;
    }

    L->total -= o->qty;
    orders[o->id] = NULL;

    if (L->head == NULL)
    {
        remove_level(L, o->side);
    }

    free(o);
}

void remove_level(level *L, char side)
{
    if (L->prev != NULL)
    {
        L->prev->next = L->next;
    }
    else
    {
        if (side == 'B')
        {
            bids = L->next;
        }
        else
        {
            asks = L->next;
        }
    }

    if (L->next != NULL)
    {
        L->next->prev = L->prev;
    }

    free(L);
}

void cancel_order(int id)
{
    if (id < 0 || id >= MAX_ORDERS || orders[id] == NULL)
    {
        return;
    }
    remove_order(orders[id]);
}

void execute_order(int id, int qty)
{
    if (id < 0 || id >= MAX_ORDERS || orders[id] == NULL
        || qty <= 0 || qty > MAX_QTY)
    {
        return;
    }

    order *o = orders[id];

    if (qty >= o->qty)
    {
        remove_order(o);
    }
    else
    {
        o->qty -= qty;
        o->level->total -= qty;
    }
}

void print_bbo(void)
{
    if (bids != NULL)
    {
        printf("%" PRIu32 " %d ", bids->price, bids->total);
    }
    else
    {
        printf("0 0 ");
    }

    if (asks != NULL)
    {
        printf("%" PRIu32 " %d\n", asks->price, asks->total);
    }
    else
    {
        printf("0 0\n");
    }
}

void free_side(level *L)
{
    while (L != NULL)
    {
        order *o = L->head;
        while (o != NULL)
        {
            order *next_o = o->next;
            free(o);
            o = next_o;
        }
        level *next_L = L->next;
        free(L);
        L = next_L;
    }
}