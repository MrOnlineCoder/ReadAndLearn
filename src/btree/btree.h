#ifndef BTREE_H
#define BTREE_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Toy B-tree (Comer, "The Ubiquitous B-Tree", 1979).
 *
 *  NOT thread-safe, no locking
 *  Keys are unique.
 *  The tree never owns data it gets from user
 */

typedef unsigned short btree_key_t;

typedef struct btree btree_t;

typedef struct {
    btree_key_t key;
    void* data;
} btree_entry_t;

/* Creates an empty tree of order d (each non-root node holds d..2d keys).
 * d < 1 triggers an assert. Returns NULL on allocation failure. */
btree_t* btree_init(int d);

/* Returns the entry for `key`, or NULL if absent.
 * The pointer is read-only and becomes INVALID after any insert/delete,
 * since splits/merges/redistribution move entries between nodes. */
const btree_entry_t* btree_find(const btree_t* tree, btree_key_t key);

bool btree_exists(const btree_t* tree, btree_key_t key);

/* Inserts (key, data). Returns false if `key` already exists
 * (tree unchanged) or on allocation failure. */
bool btree_insert(btree_t* tree, btree_key_t key, void* data);

/* Removes `key`. Returns false if `key` is absent (tree unchanged). */
bool btree_delete(btree_t* tree, btree_key_t key);

/* Number of keys stored. */
size_t btree_size(const btree_t* tree);

/* Number of levels: 0 for an empty tree, 1 when the root is a leaf. */
int btree_height(const btree_t* tree);

/* Callback for btree_range. Return false to stop the traversal early. */
typedef bool (*btree_visit_fn)(btree_key_t key, void* data, void* ctx);

/* Visits every key in [lo, hi] (inclusive) in ascending order.
 * The tree must not be modified from inside `fn`. lo > hi visits nothing. */
void btree_range(const btree_t* tree, btree_key_t lo, btree_key_t hi,
                 btree_visit_fn fn, void* ctx);

/* Verifies structural invariants; returns true if all hold:
 *  - every non-root node holds d..2d keys; root holds 1..2d (or tree is empty)
 *  - keys within a node are strictly ascending
 *  - separators: all keys in child i < key[i] < all keys in child i+1
 *  - internal node with k keys has exactly k+1 children
 *  - all leaves are at the same depth
 *  - key count matches btree_size() */
bool btree_check(const btree_t* tree);

/* Bytes currently allocated by the tree (tree struct + all nodes). */
size_t btree_mem_total_usage(const btree_t* tree);

/* Debug: prints the tree structure to stdout, one node per line,
 * children indented under their parent (c0..cn = child index). */
void btree_dump(const btree_t* tree);

/* Frees the tree and all its nodes (not the user's data). */
void btree_destroy(btree_t* tree);

#endif
