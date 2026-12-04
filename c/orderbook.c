// orderbook.c: limit order book
//
// Reads one message per line from stdin, e.g.
//     ADD 1 BUY 10000 300
//     CANCEL 4
//     EXECUTE 1 300
// After every non-blank line, prints:  bid_price bid_qty ask_price ask_qty
// (0 0 for a side with no orders). Prices are integers in cents.
// Invalid or unknown messages leave the book unchanged but still print a
// line, so output line N always matches input line N.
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

// A level's total is at most MAX_ORDERS * MAX_QTY, so it can never overflow.
_Static_assert((long long)MAX_ORDERS * MAX_QTY <= INT_MAX,
               "level total could overflow int");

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

level *bids = NULL;
level *asks = NULL;
order *orders[MAX_ORDERS];

//bid: higher price is better , comes first
//ask: lower price is better, comes first

//Helper functions
int parse_num(const char *s, long long min, long long max, long long *out);
int comes_before(char side, uint32_t a, uint32_t b);
level *new_level(uint32_t price);
level *find_or_create_level(char side, uint32_t price);
void remove_order(order *o);
void remove_level(level *L, char side);

//Message functions
void add_order(int id, char side, uint32_t price, int qty);
void cancel_order(int id);
void execute_order(int id, int qty);
void print_bbo(void); // prints best bid + best ask after each line
void free_side(level *L);

int main(void)
{
    char line[MAX_LINE];

    while (fgets(line, sizeof line, stdin) != NULL)
    {
        char type[10];

        // line longer than the buffer: throw away the rest of it and treat
        // the whole line as invalid (no valid message is this long)
        if (strchr(line, '\n') == NULL && !feof(stdin))
        {
            int c;
            while ((c = getchar()) != '\n' && c != EOF)
            {
            }
            print_bbo();
            continue;
        }

        // read just the first word, skip blank lines
        if (sscanf(line, "%9s", type) != 1)
        {
            continue;
        }

        // numbers are read as words first, then checked by parse_num, so a
        // number too big for its field is rejected instead of wrapping around
        char w_id[32], w_price[32], w_qty[32];
        long long id, price, qty;

        if (strcmp(type, "ADD") == 0)
        {
            char side_word[10];
            // %*s skips the word "ADD" we already read
            if (sscanf(line, "%*s %31s %9s %31s %31s", w_id, side_word, w_price, w_qty) == 4
                && parse_num(w_id, 0, MAX_ORDERS - 1, &id)
                && parse_num(w_price, 1, MAX_PRICE, &price)
                && parse_num(w_qty, 1, MAX_QTY, &qty))
            {
                // only exactly BUY or SELL is accepted
                if (strcmp(side_word, "BUY") == 0)
                {
                    add_order((int)id, 'B', (uint32_t)price, (int)qty);
                }
                else if (strcmp(side_word, "SELL") == 0)
                {
                    add_order((int)id, 'S', (uint32_t)price, (int)qty);
                }
            }
        }
        else if (strcmp(type, "CANCEL") == 0)
        {
            if (sscanf(line, "%*s %31s", w_id) == 1
                && parse_num(w_id, 0, MAX_ORDERS - 1, &id))
            {
                cancel_order((int)id);
            }
        }
        else if (strcmp(type, "EXECUTE") == 0)
        {
            if (sscanf(line, "%*s %31s %31s", w_id, w_qty) == 2
                && parse_num(w_id, 0, MAX_ORDERS - 1, &id)
                && parse_num(w_qty, 1, MAX_QTY, &qty))
            {
                execute_order((int)id, (int)qty);
            }
        }
        // unknown message type: book unchanged, but still print a line

        print_bbo();
    }

    free_side(bids);
    free_side(asks);
    return 0;
}

// Read a whole word as a base-10 number in [min, max].
// Returns 1 and sets *out on success; 0 if it isn't a number or is out of range.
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

//malloc a new level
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
    //case 1: empty, new level is the only one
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
    //already exists at the front, then just reuse
    if (front->price == price)
    {
        return front;
    }

    //case 2: new best price comes , insert it at the front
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
    //case 3: walk through the list , then check the level after each step , then insert accordingly
    for (level *ptr = front; ptr != NULL; ptr = ptr->next)
    {
        //new levels goes to the end
        if (ptr->next == NULL)
        {
            level *L = new_level(price);
            ptr->next = L;
            L->prev = ptr;
            return L;
        }

        //already exists further, then reuse
        if (ptr->next->price == price)
        {
            return ptr->next;
        }

        //new level is in between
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
        L->tail->next = o;// old last order -> new order
    }
    else
    {
        L->head = o;//new order is the front
    }
    L->tail = o;

    L->total += qty; //keeping count for level's total
    orders[id] = o;//so cancel/execute functions can find it by its id

}

//removal funcs
void remove_order(order *o)
{
    level *L = o->level;   // the level pointer ->  straight to its row

    if (o->prev != NULL)
    {
        o->prev->next = o->next; // left neighbour skips over o
    }
    else
    {
        L->head = o->next;  // o was the front: next order becomes the front
    }

    if (o->next != NULL)
    {
        o->next->prev = o->prev; // right neighbour skips back over o
    }
    else
    {
        L->tail = o->prev;   // o was the back: previous order becomes the back
    }

    L->total -= o->qty;       // its shares are no longer waiting here
    orders[o->id] = NULL;     // the ID is free again

    if (L->head == NULL)      // the line is now empty...
    {
        remove_level(L, o->side); // ...so the price level goes too
    }

    free(o);             // LAST: the lines above still read o's fields
}

void remove_level(level *L, char side)
{
    if (L->prev != NULL)
    {
        L->prev->next = L->next; // better level skips over L
    }
    else
    {
        // L was the best level: move this side's front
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
        L->next->prev = L->prev; // worse level points back past L
    }
    // no else, the level lists have no tail marker

    free(L);
}

// CANCEL, take an order off the book completely
void cancel_order(int id)
{
    if (id < 0 || id >= MAX_ORDERS || orders[id] == NULL)
    {
        return;
    }
    remove_order(orders[id]);
}

// EXECUTE, some or all of an order's shares traded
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
        // fully filled:nothing left waiting, so it leaves the book
        remove_order(o);
    }
    else
    {
        // partly filled:it keeps its place in line, just with fewer shares
        o->qty -= qty;
        o->level->total -= qty;
    }
}

//print: best bid price , its total , best ask price , its total
//lists are sorted, so the best level simply at the front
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

//Need to free every level and every order
void free_side(level *L)
{
    while (L != NULL)
    {
        order *o = L->head;
        while (o != NULL)
        {
            order *next_o = o->next; //save before free
            free(o);
            o = next_o;
        }
        level *next_L = L->next; //save before free
        free(L);
        L = next_L;
    }
}
