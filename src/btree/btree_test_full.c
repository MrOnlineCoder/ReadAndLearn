/*
 * Black-box tests for btree.h. Uses only the public API and the C standard library.
 *
 * Strategy:
 *  - An "oracle" (a plain array indexed by key; the key space is only 65536)
 *    holds the expected contents. Every tree operation is compared against it.
 *  - btree_check() is called after every mutation (or periodically on large runs),
 *    so a broken split / underflow is reported at the operation that caused it.
 *  - btree_height() is checked against the min/max height possible for n keys
 *    in a tree of order d.
 *
 * Usage: btree_test [seed]     (seed makes random tests reproducible)
 */
#include "btree.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEY_SPACE 65536u
#define MAX_KEY   65535u

/* ------------------------------------------------------------------------- */
/* Minimal test harness                                                       */
/* ------------------------------------------------------------------------- */

static int         g_failures;
static long        g_checks;
static const char* g_test = "?";
static int         g_order;

static void report(const char* file, int line, const char* expr, const char* fmt, ...) {
    va_list ap;
    fprintf(stderr, "  FAIL %s:%d [%s, d=%d]\n       expected: %s\n       ", file, line, g_test,
            g_order, expr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    g_failures++;
}

/* On failure: report and return `ret` from the enclosing function (stop that test). */
#define CHECK_RET(ret, cond, ...)                                    \
    do {                                                             \
        g_checks++;                                                  \
        if (!(cond)) {                                               \
            report(__FILE__, __LINE__, #cond, __VA_ARGS__);          \
            return ret;                                              \
        }                                                            \
    } while (0)

#define CHECK(cond, ...)  CHECK_RET(, cond, __VA_ARGS__)      /* in void tests   */
#define VERIFY(cond, ...) CHECK_RET(false, cond, __VA_ARGS__) /* in bool helpers */

#define RUN(fn, d)                                                          \
    do {                                                                    \
        int before_ = g_failures;                                           \
        g_test = #fn;                                                       \
        g_order = (d);                                                      \
        fn(d);                                                              \
        printf("%-4s %s(d=%d)\n", g_failures == before_ ? "ok" : "FAIL", #fn, (d)); \
        fflush(stdout);                                                     \
    } while (0)

/* ------------------------------------------------------------------------- */
/* Deterministic PRNG (xorshift64*), so runs are identical on every platform. */
/* ------------------------------------------------------------------------- */

static uint64_t g_rng;

static uint32_t rng_next(void) {
    g_rng ^= g_rng >> 12;
    g_rng ^= g_rng << 25;
    g_rng ^= g_rng >> 27;
    return (uint32_t)((g_rng * 2685821657736338717ull) >> 32);
}

static uint32_t rng_below(uint32_t n) { return rng_next() % n; }

static void shuffle(btree_key_t* a, size_t n) {
    for (size_t i = n; i > 1; i--) {
        size_t j = rng_below((uint32_t)i);
        btree_key_t tmp = a[i - 1];
        a[i - 1] = a[j];
        a[j] = tmp;
    }
}

/* ------------------------------------------------------------------------- */
/* Oracle + payloads                                                          */
/* ------------------------------------------------------------------------- */

/* Distinct, recognizable data pointer per key: &g_payload[key]. */
static char g_payload[KEY_SPACE];
static char g_other_payload;
#define PAYLOAD(k) ((void*)&g_payload[(k)])

typedef struct {
    bool   present[KEY_SPACE];
    void*  data[KEY_SPACE];
    size_t n;
} oracle_t;

static oracle_t g_oracle;

static void oracle_reset(void) { memset(&g_oracle, 0, sizeof g_oracle); }

static void oracle_put(btree_key_t k, void* data) {
    if (!g_oracle.present[k]) g_oracle.n++;
    g_oracle.present[k] = true;
    g_oracle.data[k] = data;
}

static void oracle_del(btree_key_t k) {
    if (g_oracle.present[k]) g_oracle.n--;
    g_oracle.present[k] = false;
    g_oracle.data[k] = NULL;
}

/* ------------------------------------------------------------------------- */
/* Range collector                                                            */
/* ------------------------------------------------------------------------- */

typedef struct {
    btree_key_t keys[KEY_SPACE];
    void*       data[KEY_SPACE];
    size_t      n;     /* number of callback invocations */
    size_t      limit; /* stop (return false) after this many visits */
} collector_t;

static collector_t g_col;

static bool collect_fn(btree_key_t key, void* data, void* ctx) {
    collector_t* c = ctx;
    if (c->n < KEY_SPACE) {
        c->keys[c->n] = key;
        c->data[c->n] = data;
    }
    c->n++;
    return c->n < c->limit;
}

static void collect(const btree_t* t, btree_key_t lo, btree_key_t hi, size_t limit) {
    g_col.n = 0;
    g_col.limit = limit;
    btree_range(t, lo, hi, collect_fn, &g_col);
}

/* ------------------------------------------------------------------------- */
/* Verification helpers                                                       */
/* ------------------------------------------------------------------------- */

static unsigned long long sat_pow(unsigned long long base, int exp) {
    unsigned long long r = 1;
    for (int i = 0; i < exp; i++) {
        if (r > (1ull << 40)) return 1ull << 41; /* saturate: far above KEY_SPACE */
        r *= base;
    }
    return r;
}

/*
 * A B-tree of order d and height h holds:
 *   at least 2(d+1)^(h-1) - 1 keys  (root has 1 key, every other node d keys)
 *   at most  (2d+1)^h     - 1 keys  (every node full, 2d keys)
 * Lower bound <=> Comer's h <= 1 + log_{d+1}((n+1)/2): the tree is guaranteed shallow.
 */
static bool height_ok(int d, size_t n, int h) {
    if (n == 0) return h == 0;
    if (h < 1) return false;
    unsigned long long min_keys = 2 * sat_pow((unsigned long long)d + 1, h - 1) - 1;
    unsigned long long max_keys = sat_pow(2 * (unsigned long long)d + 1, h) - 1;
    return n >= min_keys && n <= max_keys;
}

/* Cheap per-operation structural check. */
static bool verify_structure(const btree_t* t, int d) {
    VERIFY(btree_size(t) == g_oracle.n, "btree_size=%zu, oracle=%zu", btree_size(t), g_oracle.n);
    VERIFY(btree_check(t), "btree_check failed with %zu keys", g_oracle.n);
    int h = btree_height(t);
    VERIFY(height_ok(d, g_oracle.n, h), "height %d impossible for n=%zu keys at order d=%d", h,
           g_oracle.n, d);
    return true;
}

/* Expensive full comparison: every key in the key space + full ordered scan. */
static bool verify_contents(const btree_t* t) {
    for (uint32_t k = 0; k < KEY_SPACE; k++) {
        const btree_entry_t* e = btree_find(t, (btree_key_t)k);
        if (g_oracle.present[k]) {
            VERIFY(e != NULL, "key %u should be present", k);
            VERIFY(e->key == k, "find(%u) returned entry with key %u", k, e->key);
            VERIFY(e->data == g_oracle.data[k], "find(%u) returned wrong data pointer", k);
        } else {
            VERIFY(e == NULL, "key %u should be absent", k);
        }
    }

    collect(t, 0, MAX_KEY, SIZE_MAX);
    VERIFY(g_col.n == g_oracle.n, "full range visited %zu keys, expected %zu", g_col.n, g_oracle.n);
    size_t i = 0;
    for (uint32_t k = 0; k < KEY_SPACE; k++) {
        if (!g_oracle.present[k]) continue;
        VERIFY(g_col.keys[i] == k, "full range position %zu: got key %u, expected %u", i,
               g_col.keys[i], k);
        VERIFY(g_col.data[i] == g_oracle.data[k], "full range: wrong data for key %u", k);
        i++;
    }
    return true;
}

/* Range [lo, hi] must visit exactly the oracle keys in that interval, ascending. */
static bool verify_range(const btree_t* t, btree_key_t lo, btree_key_t hi) {
    collect(t, lo, hi, SIZE_MAX);
    size_t i = 0;
    if (lo <= hi) {
        for (uint32_t k = lo; k <= hi; k++) {
            if (!g_oracle.present[k]) continue;
            VERIFY(i < g_col.n, "range [%u,%u] missed key %u", lo, hi, k);
            VERIFY(g_col.keys[i] == k, "range [%u,%u] position %zu: got %u, expected %u", lo, hi,
                   i, g_col.keys[i], k);
            VERIFY(g_col.data[i] == g_oracle.data[k], "range [%u,%u]: wrong data for key %u", lo,
                   hi, k);
            i++;
        }
    }
    VERIFY(g_col.n == i, "range [%u,%u] visited %zu keys, expected %zu", lo, hi, g_col.n, i);
    return true;
}

static btree_t* new_tree(int d) {
    oracle_reset();
    return btree_init(d);
}

/* ------------------------------------------------------------------------- */
/* Tests                                                                      */
/* ------------------------------------------------------------------------- */

static void test_empty_tree(int d) {
    btree_t* t = new_tree(d);
    CHECK(t != NULL, "btree_init returned NULL");
    CHECK(btree_size(t) == 0, "size=%zu", btree_size(t));
    CHECK(btree_height(t) == 0, "height=%d", btree_height(t));
    CHECK(btree_check(t), "empty tree must be valid");
    CHECK(btree_find(t, 0) == NULL, "find on empty tree");
    CHECK(btree_find(t, MAX_KEY) == NULL, "find on empty tree");
    CHECK(!btree_delete(t, 0), "delete on empty tree must return false");
    CHECK(btree_size(t) == 0, "size changed after failed delete");
    collect(t, 0, MAX_KEY, SIZE_MAX);
    CHECK(g_col.n == 0, "range on empty tree visited %zu keys", g_col.n);
    CHECK(btree_mem_total_usage(t) > 0, "tree struct itself is allocated");
    btree_destroy(t);
}

static void test_single_key(int d) {
    btree_t* t = new_tree(d);
    CHECK(btree_insert(t, 42, PAYLOAD(42)), "first insert must succeed");
    CHECK(btree_size(t) == 1, "size=%zu", btree_size(t));
    CHECK(btree_height(t) == 1, "single key: root is a leaf, height=%d", btree_height(t));
    CHECK(btree_check(t), "invalid after one insert");

    const btree_entry_t* e = btree_find(t, 42);
    CHECK(e != NULL && e->key == 42 && e->data == PAYLOAD(42), "find(42) wrong");
    CHECK(btree_find(t, 41) == NULL && btree_find(t, 43) == NULL, "neighbours must be absent");

    CHECK(!btree_insert(t, 42, &g_other_payload), "duplicate insert must return false");
    CHECK(btree_size(t) == 1, "duplicate insert changed size");
    e = btree_find(t, 42);
    CHECK(e != NULL && e->data == PAYLOAD(42), "duplicate insert must not overwrite data");

    CHECK(btree_delete(t, 42), "delete existing key");
    CHECK(!btree_delete(t, 42), "second delete must return false");
    CHECK(btree_size(t) == 0 && btree_height(t) == 0, "tree must be empty again");
    CHECK(btree_check(t), "invalid after deleting last key");
    CHECK(btree_find(t, 42) == NULL, "deleted key still found");
    btree_destroy(t);
}

static void test_extreme_keys_and_null_data(int d) {
    btree_t* t = new_tree(d);
    CHECK(btree_insert(t, 0, NULL), "insert key 0 with NULL data");
    CHECK(btree_insert(t, MAX_KEY, PAYLOAD(MAX_KEY)), "insert max key");
    oracle_put(0, NULL);
    oracle_put(MAX_KEY, PAYLOAD(MAX_KEY));

    const btree_entry_t* e = btree_find(t, 0);
    CHECK(e != NULL, "NULL data must not look like a missing key");
    CHECK(e->key == 0 && e->data == NULL, "find(0) wrong");
    CHECK(verify_structure(t, d), "structure");
    CHECK(verify_contents(t), "contents");
    CHECK(verify_range(t, 0, 0), "range [0,0]");
    CHECK(verify_range(t, MAX_KEY, MAX_KEY), "range [max,max]");
    btree_destroy(t);
}

/* Insert keys in a given order, then delete in a given order; full checks at every step. */
static bool insert_then_delete(int d, const btree_key_t* ins, const btree_key_t* del, size_t n) {
    btree_t* t = new_tree(d);
    VERIFY(t != NULL, "btree_init returned NULL");

    int prev_h = 0;
    for (size_t i = 0; i < n; i++) {
        VERIFY(btree_insert(t, ins[i], PAYLOAD(ins[i])), "insert #%zu (key %u) failed", i, ins[i]);
        oracle_put(ins[i], PAYLOAD(ins[i]));
        VERIFY(verify_structure(t, d), "after insert #%zu (key %u)", i, ins[i]);
        int h = btree_height(t);
        VERIFY(h == prev_h || h == prev_h + 1,
               "insert #%zu: height %d -> %d (B-trees grow by at most one level, at the root)", i,
               prev_h, h);
        prev_h = h;
    }
    VERIFY(verify_contents(t), "after all inserts");

    for (size_t i = 0; i < n; i++) {
        VERIFY(btree_delete(t, del[i]), "delete #%zu (key %u) failed", i, del[i]);
        oracle_del(del[i]);
        VERIFY(btree_find(t, del[i]) == NULL, "key %u still found after delete", del[i]);
        VERIFY(verify_structure(t, d), "after delete #%zu (key %u)", i, del[i]);
        int h = btree_height(t);
        VERIFY(h == prev_h || h == prev_h - 1,
               "delete #%zu: height %d -> %d (B-trees shrink by at most one level, at the root)",
               i, prev_h, h);
        prev_h = h;
        if (i % 97 == 0) VERIFY(verify_contents(t), "after delete #%zu", i);
    }
    VERIFY(btree_height(t) == 0, "empty tree must have height 0");
    btree_destroy(t);
    return true;
}

static btree_key_t g_ins[KEY_SPACE], g_del[KEY_SPACE];

static void test_ascending(int d) {
    const size_t n = 1500;
    for (size_t i = 0; i < n; i++) g_ins[i] = g_del[i] = (btree_key_t)i;
    CHECK(insert_then_delete(d, g_ins, g_del, n), "ascending insert, ascending delete");
}

static void test_descending(int d) {
    const size_t n = 1500;
    for (size_t i = 0; i < n; i++) g_ins[i] = g_del[i] = (btree_key_t)(n - 1 - i);
    CHECK(insert_then_delete(d, g_ins, g_del, n), "descending insert, descending delete");
}

static void test_ascending_insert_descending_delete(int d) {
    const size_t n = 1500;
    for (size_t i = 0; i < n; i++) {
        g_ins[i] = (btree_key_t)i;
        g_del[i] = (btree_key_t)(n - 1 - i);
    }
    CHECK(insert_then_delete(d, g_ins, g_del, n), "ascending insert, descending delete");
}

static void test_zigzag(int d) {
    /* Alternating from both ends hits leftmost and rightmost paths in turn. */
    const size_t n = 1500;
    for (size_t i = 0; i < n; i++) {
        g_ins[i] = (btree_key_t)(i % 2 ? n - 1 - i / 2 : i / 2);
        g_del[i] = (btree_key_t)(i * 7 % n); /* 7 is coprime with 1500 -> a permutation */
    }
    CHECK(insert_then_delete(d, g_ins, g_del, n), "zigzag insert, strided delete");
}

static void test_random_order(int d) {
    const size_t n = 2000;
    for (size_t i = 0; i < n; i++) g_ins[i] = g_del[i] = (btree_key_t)(i * 31); /* sparse keys */
    shuffle(g_ins, n);
    shuffle(g_del, n);
    CHECK(insert_then_delete(d, g_ins, g_del, n), "random insert, random delete");
}

/* Random mix of insert/delete/find on a small key range, so collisions are frequent. */
static bool fuzz(int d, uint32_t key_range, size_t ops, size_t check_every) {
    btree_t* t = new_tree(d);
    VERIFY(t != NULL, "btree_init returned NULL");

    for (size_t i = 0; i < ops; i++) {
        btree_key_t k = (btree_key_t)rng_below(key_range);
        uint32_t r = rng_below(100);
        if (r < 50) {
            bool expected = !g_oracle.present[k];
            bool got = btree_insert(t, k, PAYLOAD(k));
            VERIFY(got == expected, "op %zu: insert(%u) returned %d, expected %d", i, k, got,
                   expected);
            if (expected) oracle_put(k, PAYLOAD(k));
        } else if (r < 90) {
            bool expected = g_oracle.present[k];
            bool got = btree_delete(t, k);
            VERIFY(got == expected, "op %zu: delete(%u) returned %d, expected %d", i, k, got,
                   expected);
            oracle_del(k);
        } else {
            const btree_entry_t* e = btree_find(t, k);
            VERIFY((e != NULL) == g_oracle.present[k], "op %zu: find(%u) presence wrong", i, k);
            VERIFY(e == NULL || (e->key == k && e->data == PAYLOAD(k)), "op %zu: find(%u) entry wrong",
                   i, k);
        }
        VERIFY(btree_size(t) == g_oracle.n, "op %zu: size=%zu, expected %zu", i, btree_size(t),
               g_oracle.n);
        if (i % check_every == 0) VERIFY(verify_structure(t, d), "after op %zu", i);
        if (i % (check_every * 500) == 0) VERIFY(verify_contents(t), "after op %zu", i);
    }
    VERIFY(verify_structure(t, d), "end of fuzz");
    VERIFY(verify_contents(t), "end of fuzz");

    /* Drain everything that's left. */
    for (uint32_t k = 0; k < key_range; k++) {
        if (!g_oracle.present[k]) continue;
        VERIFY(btree_delete(t, (btree_key_t)k), "drain: delete(%u) failed", k);
        oracle_del((btree_key_t)k);
        if (k % check_every == 0) VERIFY(verify_structure(t, d), "drain after key %u", k);
    }
    VERIFY(btree_size(t) == 0 && btree_height(t) == 0 && btree_check(t), "not empty after drain");
    btree_destroy(t);
    return true;
}

static void test_fuzz_dense(int d) { CHECK(fuzz(d, 64, 20000, 1), "fuzz, 64 keys"); }
static void test_fuzz_medium(int d) { CHECK(fuzz(d, 2048, 40000, 1), "fuzz, 2048 keys"); }
static void test_fuzz_wide(int d) { CHECK(fuzz(d, KEY_SPACE, 100000, 512), "fuzz, full key space"); }

static void test_full_key_space(int d) {
    btree_t* t = new_tree(d);
    CHECK(t != NULL, "btree_init returned NULL");
    for (uint32_t k = 0; k < KEY_SPACE; k++) g_ins[k] = g_del[k] = (btree_key_t)k;
    shuffle(g_ins, KEY_SPACE);
    shuffle(g_del, KEY_SPACE);

    for (uint32_t i = 0; i < KEY_SPACE; i++) {
        CHECK(btree_insert(t, g_ins[i], PAYLOAD(g_ins[i])), "insert #%u (key %u)", i, g_ins[i]);
        oracle_put(g_ins[i], PAYLOAD(g_ins[i]));
        if (i % 4096 == 0) CHECK(verify_structure(t, d), "after insert #%u", i);
    }
    CHECK(btree_size(t) == KEY_SPACE, "every key inserted, size=%zu", btree_size(t));
    CHECK(verify_structure(t, d), "full tree");
    CHECK(verify_contents(t), "full tree");
    CHECK(!btree_insert(t, (btree_key_t)rng_below(KEY_SPACE), &g_other_payload),
          "insert into a full key space must be a duplicate");

    for (uint32_t i = 0; i < KEY_SPACE; i++) {
        CHECK(btree_delete(t, g_del[i]), "delete #%u (key %u)", i, g_del[i]);
        oracle_del(g_del[i]);
        if (i % 4096 == 0) CHECK(verify_structure(t, d), "after delete #%u", i);
    }
    CHECK(btree_size(t) == 0 && btree_height(t) == 0 && btree_check(t), "not empty after deletes");
    btree_destroy(t);
}

static void test_reuse_after_emptying(int d) {
    btree_t* t = new_tree(d);
    for (int round = 0; round < 3; round++) {
        for (uint32_t k = 0; k < 500; k++) {
            CHECK(btree_insert(t, (btree_key_t)(k * 3 + round), PAYLOAD(k * 3 + round)),
                  "round %d insert", round);
            oracle_put((btree_key_t)(k * 3 + round), PAYLOAD(k * 3 + round));
        }
        CHECK(verify_structure(t, d), "round %d filled", round);
        CHECK(verify_contents(t), "round %d filled", round);
        for (uint32_t k = 0; k < 500; k++) {
            CHECK(btree_delete(t, (btree_key_t)(k * 3 + round)), "round %d delete", round);
            oracle_del((btree_key_t)(k * 3 + round));
        }
        CHECK(verify_structure(t, d), "round %d emptied", round);
    }
    btree_destroy(t);
}

static void test_range(int d) {
    btree_t* t = new_tree(d);
    /* Multiples of 3 below 3000, plus both extreme keys. */
    for (uint32_t k = 0; k < 3000; k += 3) {
        CHECK(btree_insert(t, (btree_key_t)k, PAYLOAD(k)), "insert %u", k);
        oracle_put((btree_key_t)k, PAYLOAD(k));
    }
    CHECK(btree_insert(t, MAX_KEY, PAYLOAD(MAX_KEY)), "insert max key");
    oracle_put(MAX_KEY, PAYLOAD(MAX_KEY));
    CHECK(verify_structure(t, d), "setup");

    CHECK(verify_range(t, 0, MAX_KEY), "full range");
    CHECK(verify_range(t, 300, 600), "bounds are present keys (inclusive on both ends)");
    CHECK(verify_range(t, 301, 599), "bounds are absent keys");
    CHECK(verify_range(t, 301, 302), "range containing no keys");
    CHECK(verify_range(t, 900, 900), "lo == hi, present");
    CHECK(verify_range(t, 901, 901), "lo == hi, absent");
    CHECK(verify_range(t, 600, 300), "lo > hi visits nothing");
    CHECK(verify_range(t, 3000, 65534), "gap before the last key");
    CHECK(verify_range(t, 2997, MAX_KEY), "tail of the tree");
    CHECK(verify_range(t, 0, 2), "head of the tree");

    for (int i = 0; i < 300; i++) {
        btree_key_t lo = (btree_key_t)rng_below(3100), hi = (btree_key_t)rng_below(3100);
        CHECK(verify_range(t, lo, hi), "random range [%u,%u]", lo, hi);
    }

    /* Early stop: callback returning false must end the traversal immediately. */
    const size_t limits[] = {1, 2, 5, 100, 999, 1000};
    for (size_t i = 0; i < sizeof limits / sizeof limits[0]; i++) {
        collect(t, 0, MAX_KEY, limits[i]);
        CHECK(g_col.n == limits[i], "limit %zu: callback called %zu times", limits[i], g_col.n);
        for (size_t j = 0; j < g_col.n; j++)
            CHECK(g_col.keys[j] == j * 3, "limit %zu: position %zu got key %u", limits[i], j,
                  g_col.keys[j]);
    }
    collect(t, 900, 2000, 3);
    CHECK(g_col.n == 3 && g_col.keys[0] == 900 && g_col.keys[2] == 906, "early stop mid-range");
    btree_destroy(t);
}

static void test_independent_trees(int d) {
    btree_t* a = new_tree(d);
    btree_t* b = btree_init(d + 1);
    CHECK(a != NULL && b != NULL, "btree_init returned NULL");
    for (uint32_t k = 0; k < 400; k++) {
        CHECK(btree_insert(a, (btree_key_t)(2 * k), PAYLOAD(2 * k)), "insert into a");
        CHECK(btree_insert(b, (btree_key_t)(2 * k + 1), PAYLOAD(2 * k + 1)), "insert into b");
    }
    CHECK(btree_size(a) == 400 && btree_size(b) == 400, "sizes");
    CHECK(btree_check(a) && btree_check(b), "both valid");
    for (uint32_t k = 0; k < 800; k++) {
        bool even = (k % 2) == 0;
        CHECK((btree_find(a, (btree_key_t)k) != NULL) == even, "tree a, key %u", k);
        CHECK((btree_find(b, (btree_key_t)k) != NULL) == !even, "tree b, key %u", k);
    }
    btree_destroy(a);
    CHECK(btree_check(b) && btree_size(b) == 400, "destroying a must not affect b");
    btree_destroy(b);
}

static void test_mem_usage(int d) {
    btree_t* t = new_tree(d);
    size_t empty = btree_mem_total_usage(t);
    for (uint32_t k = 0; k < 5000; k++) btree_insert(t, (btree_key_t)k, NULL);
    size_t full = btree_mem_total_usage(t);
    CHECK(full > empty, "memory must grow with keys: empty=%zu, full=%zu", empty, full);
    CHECK(full >= 5000 * sizeof(btree_key_t), "5000 keys cannot fit in %zu bytes", full);
    for (uint32_t k = 0; k < 5000; k++) btree_delete(t, (btree_key_t)k);
    size_t emptied = btree_mem_total_usage(t);
    CHECK(emptied < full, "memory must be released on delete: full=%zu, emptied=%zu", full,
          emptied);
    btree_destroy(t);
}

/* ------------------------------------------------------------------------- */

int main(int argc, char** argv) {
    uint64_t seed = argc > 1 ? strtoull(argv[1], NULL, 0) : 0x9E3779B97F4A7C15ull;
    if (seed == 0) seed = 1; /* xorshift state must be non-zero */
    g_rng = seed;
    printf("seed: %llu\n", (unsigned long long)seed);

    /* d=1 is the 2-3 tree: most splits/merges per key, so the harshest case. */
    const int orders[] = {1, 2, 3, 4, 7, 16, 64};
    for (size_t i = 0; i < sizeof orders / sizeof orders[0]; i++) {
        int d = orders[i];
        printf("--- order d=%d (%d..%d keys per node)\n", d, d, 2 * d);
        RUN(test_empty_tree, d);
        RUN(test_single_key, d);
        RUN(test_extreme_keys_and_null_data, d);
        RUN(test_ascending, d);
        RUN(test_descending, d);
        RUN(test_ascending_insert_descending_delete, d);
        RUN(test_zigzag, d);
        RUN(test_random_order, d);
        RUN(test_reuse_after_emptying, d);
        RUN(test_range, d);
        RUN(test_independent_trees, d);
        RUN(test_mem_usage, d);
        RUN(test_fuzz_dense, d);
        RUN(test_fuzz_medium, d);
        RUN(test_fuzz_wide, d);
        RUN(test_full_key_space, d);
    }

    printf("\n%ld checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
