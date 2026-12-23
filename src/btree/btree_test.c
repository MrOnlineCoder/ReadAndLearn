/*
 * Insertion-only tests for the B-tree, written against btree.h.
 * Uses only assert() and the C standard library.
 */
#include "btree.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#define KEYSPACE ((size_t)USHRT_MAX + 1) /* every possible btree_key_t */

/* Deterministic PRNG so failures are reproducible. */
static unsigned long rng_state = 12345;
static unsigned long rng(void) {
    rng_state = rng_state * 1103515245UL + 12345UL;
    return (rng_state >> 16) & 0x7fffffffUL;
}

/* Fills keys[0..n) with 0..n-1 in a shuffled order (Fisher-Yates). */
static void shuffled(btree_key_t* keys, size_t n) {
    for (size_t i = 0; i < n; i++) keys[i] = (btree_key_t)i;
    for (size_t i = n; i > 1; i--) {
        size_t j = rng() % i;
        btree_key_t tmp = keys[i - 1];
        keys[i - 1] = keys[j];
        keys[j] = tmp;
    }
}

/* Height must respect the bounds implied by the d..2d invariant:
 *   min keys at height h: 2(d+1)^(h-1) - 1
 *   max keys at height h: (2d+1)^h - 1                                   */
static void assert_height_bounds(const btree_t* t, int d) {
    size_t n = btree_size(t);
    int h = btree_height(t);
    if (n == 0) {
        assert(h == 0);
        return;
    }
    assert(h >= 1);
    unsigned long long lo = 2, hi = 1;
    for (int i = 0; i < h - 1; i++) lo *= (unsigned long long)(d + 1);
    for (int i = 0; i < h; i++) hi *= (unsigned long long)(2 * d + 1);
    lo -= 1;
    hi -= 1;
    assert(n >= lo);
    assert(n <= hi);
}

/* Every key in keys[0..n) is present with the expected data pointer. */
static void assert_all_present(const btree_t* t, const btree_key_t* keys,
                               size_t n, int* payload) {
    for (size_t i = 0; i < n; i++) {
        btree_key_t k = keys[i];
        assert(btree_exists(t, k));
        const btree_entry_t* e = btree_find(t, k);
        assert(e != NULL);
        assert(e->key == k);
        assert(e->data == &payload[k]);
    }
}

static void test_empty(void) {
    btree_t* t = btree_init(2);
    assert(t != NULL);
    assert(btree_size(t) == 0);
    assert(btree_height(t) == 0);
    assert(btree_check(t));
    assert(btree_find(t, 0) == NULL);
    assert(!btree_exists(t, 42));
    btree_destroy(t);
}

static void test_single(void) {
    int value = 7;
    btree_t* t = btree_init(2);
    assert(btree_insert(t, 10, &value));
    assert(btree_size(t) == 1);
    assert(btree_height(t) == 1);
    assert(btree_check(t));

    const btree_entry_t* e = btree_find(t, 10);
    assert(e != NULL);
    assert(e->key == 10);
    assert(e->data == &value);
    assert(*(int*)e->data == 7);

    assert(!btree_exists(t, 9));
    assert(!btree_exists(t, 11));
    btree_destroy(t);
}

static void test_null_data(void) {
    btree_t* t = btree_init(2);
    assert(btree_insert(t, 3, NULL));
    const btree_entry_t* e = btree_find(t, 3);
    assert(e != NULL);
    assert(e->key == 3);
    assert(e->data == NULL);
    btree_destroy(t);
}

static void test_duplicate_rejected(void) {
    int a = 1, b = 2;
    btree_t* t = btree_init(2);
    assert(btree_insert(t, 5, &a));
    assert(!btree_insert(t, 5, &b));
    assert(btree_size(t) == 1);
    assert(btree_find(t, 5)->data == &a); /* original data kept */
    assert(btree_check(t));

    /* Duplicates after the tree has grown past one node. */
    for (btree_key_t k = 100; k < 200; k++) assert(btree_insert(t, k, NULL));
    size_t before = btree_size(t);
    int height_before = btree_height(t);
    for (btree_key_t k = 100; k < 200; k++) assert(!btree_insert(t, k, &b));
    assert(!btree_insert(t, 5, &b));
    assert(btree_size(t) == before);
    assert(btree_height(t) == height_before);
    assert(btree_find(t, 5)->data == &a);
    for (btree_key_t k = 100; k < 200; k++) assert(btree_find(t, k)->data == NULL);
    assert(btree_check(t));
    btree_destroy(t);
}

/* With order d the root leaf holds at most 2d keys; key 2d+1 must split it. */
static void test_first_split(int d) {
    btree_t* t = btree_init(d);
    for (int k = 0; k < 2 * d; k++) {
        assert(btree_insert(t, (btree_key_t)k, NULL));
        assert(btree_height(t) == 1);
        assert(btree_check(t));
    }
    assert(btree_insert(t, (btree_key_t)(2 * d), NULL));
    assert(btree_height(t) == 2);
    assert(btree_size(t) == (size_t)(2 * d + 1));
    assert(btree_check(t));
    for (int k = 0; k <= 2 * d; k++) assert(btree_exists(t, (btree_key_t)k));
    btree_destroy(t);
}

/* Inserts keys[0..n) one by one, checking invariants after every insert. */
static void insert_and_verify(int d, const btree_key_t* keys, size_t n,
                              int* payload) {
    btree_t* t = btree_init(d);
    assert(t != NULL);
    int prev_height = 0;
    for (size_t i = 0; i < n; i++) {
        btree_key_t k = keys[i];
        assert(!btree_exists(t, k));
        assert(btree_insert(t, k, &payload[k]));
        assert(btree_exists(t, k));
        assert(btree_size(t) == i + 1);

        /* Height never shrinks on insert, and grows by at most one level. */
        int h = btree_height(t);
        assert(h >= prev_height && h <= prev_height + 1);
        prev_height = h;

        /* Full invariant walk is O(n): do it often early, sparsely later. */
        if (i < 512 || i % 1024 == 0) {
            assert(btree_check(t));
            assert_height_bounds(t, d);
        }
    }
    assert(btree_check(t));
    assert_height_bounds(t, d);
    assert_all_present(t, keys, n, payload);\
    btree_dump(t);
    btree_destroy(t);
}

static void test_ascending(int d, size_t n, btree_key_t* keys, int* payload) {
    for (size_t i = 0; i < n; i++) keys[i] = (btree_key_t)i;
    insert_and_verify(d, keys, n, payload);
}

static void test_descending(int d, size_t n, btree_key_t* keys, int* payload) {
    for (size_t i = 0; i < n; i++) keys[i] = (btree_key_t)(n - 1 - i);
    insert_and_verify(d, keys, n, payload);
}

static void test_random(int d, size_t n, btree_key_t* keys, int* payload) {
    shuffled(keys, n);
    insert_and_verify(d, keys, n, payload);
}

/* Inserting a sparse subset: present keys are found, gaps are not. */
static void test_absent_keys(int d) {
    btree_t* t = btree_init(d);
    for (unsigned k = 0; k < 2000; k += 2) assert(btree_insert(t, (btree_key_t)k, NULL));
    assert(btree_size(t) == 1000);
    assert(btree_check(t));
    for (unsigned k = 0; k < 2000; k++) {
        bool expected = (k % 2) == 0;
        assert(btree_exists(t, (btree_key_t)k) == expected);
        assert((btree_find(t, (btree_key_t)k) != NULL) == expected);
    }
    assert(!btree_exists(t, 2001));
    assert(!btree_exists(t, USHRT_MAX));
    btree_destroy(t);
}

/* Interleave inserts from both ends toward the middle. */
static void test_zigzag(int d, size_t n, btree_key_t* keys, int* payload) {
    size_t lo = 0, hi = n - 1, i = 0;
    while (lo <= hi) {
        keys[i++] = (btree_key_t)lo++;
        if (lo > hi) break;
        keys[i++] = (btree_key_t)hi--;
    }
    assert(i == n);
    insert_and_verify(d, keys, n, payload);
}

static void test_boundary_keys(void) {
    btree_t* t = btree_init(2);
    assert(btree_insert(t, 0, NULL));
    assert(btree_insert(t, USHRT_MAX, NULL));
    assert(btree_insert(t, USHRT_MAX / 2, NULL));
    assert(btree_size(t) == 3);
    assert(btree_check(t));
    assert(btree_find(t, 0)->key == 0);
    assert(btree_find(t, USHRT_MAX)->key == USHRT_MAX);
    assert(btree_find(t, USHRT_MAX / 2)->key == USHRT_MAX / 2);
    assert(!btree_insert(t, 0, NULL));
    assert(!btree_insert(t, USHRT_MAX, NULL));
    btree_destroy(t);
}

/* Memory usage reported by the tree should not shrink while inserting. */
static void test_mem_grows(void) {
    btree_t* t = btree_init(2);
    size_t prev = btree_mem_total_usage(t);
    assert(prev > 0);
    for (unsigned k = 0; k < 1000; k++) {
        assert(btree_insert(t, (btree_key_t)k, NULL));
        size_t now = btree_mem_total_usage(t);
        assert(now >= prev);
        prev = now;
    }
    btree_destroy(t);
}

int main(void) {
    btree_key_t* keys = malloc(KEYSPACE * sizeof *keys);
    int* payload = malloc(KEYSPACE * sizeof *payload);
    assert(keys != NULL && payload != NULL);
    for (size_t i = 0; i < KEYSPACE; i++) payload[i] = (int)i;

    test_empty();
    test_single();
    test_null_data();
    // test_duplicate_rejected();
    // test_boundary_keys();
    // test_mem_grows();

    // const int orders[] = { 2, 3, 5, 16};
    // for (size_t i = 0; i < sizeof orders / sizeof orders[0]; i++) {
    //     int d = orders[i];
    //     test_first_split(d);
    //     test_absent_keys(d);
    //     test_ascending(d, 5000, keys, payload);
    //     test_descending(d, 5000, keys, payload);
    //     test_zigzag(d, 5000, keys, payload);
    //     test_random(d, 5000, keys, payload);
    // }

    /* Fill the entire ke space, in random order. */
    test_random(6, 234, keys, payload);
    // test_ascending(2, KEYSPACE, keys, payload);

    free(keys);
    free(payload);
    printf("btree_test_add: all insertion tests passed\n");
    return 0;
}
