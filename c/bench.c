// bench.c: times the C order book, for comparison with the Verilog version.
//
// Reads binary messages from stdin (a file, not a pipe: it is read several
// times) and reports nanoseconds per message for:
//   book only:     messages decoded in advance; times applying them and
//                  reading the best bid and ask after each one
//   decode + book: reads the bytes through read_binary_message as well
// Output (print_bbo) is left out of both: printing costs far more than the
// book, and the FPGA's equivalent is just its output wires.
//
// Usage: ./orderbook_bench < messages.bin

#define main orderbook_main     // use everything in orderbook.c except main
#include "orderbook.c"
#undef main

#include <time.h>

#define REPS  7     // full passes over the input; the median pass is reported
#define BLOCK 100   // messages per timed block, for the spread between blocks

static uint64_t now_ns(void)
{
#ifdef __APPLE__
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);   // ~42 ns ticks on Apple Silicon
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
#endif
}

static void reset_book(void)
{
    free_side(bids);
    free_side(asks);
    bids = NULL;
    asks = NULL;
    memset(orders, 0, sizeof orders);
}

static volatile uint64_t sink;   // stops the compiler deleting the BBO reads

static uint64_t read_bbo(void)
{
    uint64_t s = 0;
    if (bids != NULL) s += bids->price + (uint64_t)bids->total;
    if (asks != NULL) s += asks->price + (uint64_t)asks->total;
    return s;
}

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static double percentile(double *v, size_t n, double p)
{
    size_t i = (size_t)(p * (double)(n - 1) + 0.5);
    return v[i];
}

int main(void)
{
    // decode every message once, keeping the invalid ones as no-ops
    size_t cap = 1 << 20, n = 0;
    message *msgs = malloc(cap * sizeof *msgs);
    char *ok = malloc(cap);
    if (msgs == NULL || ok == NULL)
    {
        fprintf(stderr, "Out of memory\n");
        return 1;
    }
    int r;
    while ((r = read_binary_message(&msgs[n])) != MSG_END)
    {
        ok[n] = (r == MSG_VALID);
        if (++n == cap)
        {
            cap *= 2;
            msgs = realloc(msgs, cap * sizeof *msgs);
            ok = realloc(ok, cap);
            if (msgs == NULL || ok == NULL)
            {
                fprintf(stderr, "Out of memory\n");
                return 1;
            }
        }
    }
    if (n < BLOCK)
    {
        fprintf(stderr, "Need at least %d messages\n", BLOCK);
        return 1;
    }

    size_t blocks_per_rep = n / BLOCK;
    double *block_ns = malloc(REPS * blocks_per_rep * sizeof(double));
    double pass_ns[REPS], decode_ns[REPS];
    size_t nb = 0;

    // book only, timed per block of BLOCK messages
    for (int rep = 0; rep < REPS; rep++)
    {
        reset_book();
        uint64_t total = 0;
        for (size_t b = 0; b < blocks_per_rep; b++)
        {
            uint64_t t0 = now_ns();
            for (size_t i = b * BLOCK; i < (b + 1) * BLOCK; i++)
            {
                if (ok[i])
                {
                    apply_message(&msgs[i]);
                }
                sink += read_bbo();
            }
            uint64_t t1 = now_ns();
            total += t1 - t0;
            block_ns[nb++] = (double)(t1 - t0) / BLOCK;
        }
        pass_ns[rep] = (double)total / (double)(blocks_per_rep * BLOCK);
    }

    // decode + book, timed per pass
    for (int rep = 0; rep < REPS; rep++)
    {
        reset_book();
        if (fseek(stdin, 0, SEEK_SET) != 0)
        {
            fprintf(stderr, "stdin must be a file: ./orderbook_bench < file.bin\n");
            return 1;
        }
        message m;
        size_t count = 0;
        uint64_t t0 = now_ns();
        while ((r = read_binary_message(&m)) != MSG_END)
        {
            if (r == MSG_VALID)
            {
                apply_message(&m);
            }
            sink += read_bbo();
            count++;
        }
        uint64_t t1 = now_ns();
        decode_ns[rep] = (double)(t1 - t0) / (double)count;
    }

    qsort(pass_ns, REPS, sizeof(double), cmp_double);
    qsort(decode_ns, REPS, sizeof(double), cmp_double);
    qsort(block_ns, nb, sizeof(double), cmp_double);

    printf("messages:       %zu, %d passes\n", n, REPS);
    printf("book only:      %.1f ns/message (median pass)\n", pass_ns[REPS / 2]);
    printf("  per %d-message block: p50 %.1f  p99 %.1f  p99.9 %.1f  max %.1f ns/message\n",
           BLOCK, percentile(block_ns, nb, 0.50), percentile(block_ns, nb, 0.99),
           percentile(block_ns, nb, 0.999), block_ns[nb - 1]);
    printf("decode + book:  %.1f ns/message (median pass)\n", decode_ns[REPS / 2]);

    reset_book();
    free(block_ns);
    free(msgs);
    free(ok);
    return 0;
}
