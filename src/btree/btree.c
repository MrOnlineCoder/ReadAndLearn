#include "btree.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <memory.h>
#include <stdio.h>

#define BTREE_MAX_KEYS(t) (t->d * 2)
#define BTREE_MAX_CHILDREN(t) (t->d * 2 + 1)

#define BTREE_KEYS_CAPACITY(t) (BTREE_MAX_KEYS(t) + 1) //for easier insertion, we allow 1 more key to be present before splitting for easier sort
#define BTREE_CHILDREN_CAPACITY(t) (BTREE_MAX_CHILDREN(t) + 1)

typedef struct btree_node {
    btree_entry_t* entries;
    struct btree_node** children; //+1 from entries count, +1 for insert buffer

    int count; //keys count!
    bool is_leaf;
    short gen;
} btree_node_t;

typedef struct btree {
    int d;

    size_t keys_in_use;
    btree_node_t* root;
    size_t mem_usage;
} btree_t;

static size_t btree_get_node_memory_footprint(btree_t* tree) {
    return BTREE_KEYS_CAPACITY(tree) * sizeof(btree_entry_t*) + BTREE_CHILDREN_CAPACITY(tree) * sizeof(btree_node_t*) + sizeof(btree_node_t);
}

static btree_node_t* btree_make_node(btree_t* tree) {
    btree_node_t* node = (btree_node_t*) malloc(sizeof(btree_node_t));

    static short gen_num = 0;

    node->count = 0;
    node->children = calloc(BTREE_CHILDREN_CAPACITY(tree), sizeof(btree_node_t*));
    node->entries = calloc(BTREE_KEYS_CAPACITY(tree), sizeof(btree_entry_t));
    node->is_leaf = true;
    node->gen = gen_num++;
    
    tree->mem_usage += btree_get_node_memory_footprint(tree);

    return node;
}

static void btree_free_node(btree_t* tree, btree_node_t* node) {
    if (!node || !tree) return;
    
    free(node->entries);

    for (int i = 0; i <= node->count; i++) {
      btree_free_node(tree, node->children[i]);
    }

    free(node->children);
    
    free(node);

    tree->mem_usage -= btree_get_node_memory_footprint(tree);
}

static int btree_entry_compare(const void* a, const void *b) {
    const btree_entry_t* ae = (const btree_entry_t*) a;
    const btree_entry_t* be = (const btree_entry_t* ) b;
    
    return ((int) ae->key) - ((int) be->key);
}

btree_t* btree_init(int d) {
    assert(d > 1);

    btree_t* tree = (btree_t*) malloc(sizeof(btree_t));

    if (!tree) return NULL;

    tree->d = d;
    tree->keys_in_use = 0;
    tree->mem_usage = 0;
    tree->root = btree_make_node(tree);

    return tree;
}

void btree_destroy(btree_t* tree) {
    assert(tree != NULL);

    btree_free_node(tree, tree->root);

    free(tree);
}

const btree_entry_t* btree_find(const btree_t* tree, btree_key_t key) {
    assert(tree != NULL);

    if (tree->keys_in_use == 0) return false;

    const btree_entry_t* result = NULL;

    const btree_node_t* node = tree->root;

    while (node != NULL) {
        bool found_inner_child = false;

        for (int i = 0; i < node->count; i++) {
            const btree_entry_t* ent = &node->entries[i];

            if (ent->key == key) {
                return ent;
            }

            if (!node->is_leaf && key < ent->key) {
                node = node->children[i];
                found_inner_child = true;
                break;
            }
        }

        //rightmost children (k_n, +infinity)
        if (!found_inner_child) {
             if (!node->is_leaf && node->children[node->count]) {
                node = node->children[node->count];
            } else {
                node = NULL; //leaf node and not found
            }
        }
    }

    return result;
}

static bool btree_check_and_split(btree_t* tree, btree_node_t* node, btree_node_t* parent) {
    if (node->count <= BTREE_MAX_KEYS(tree)) {
      return false; // no splitting required
    }

    int mid = node->count / 2;

    btree_entry_t* mid_entry = &node->entries[node->count / 2];

    btree_node_t* right = btree_make_node(tree);

    //[10, 20, 30, 40, 50] mx = 4, c = 5, mid = 2
  //[c0, c1, c2, c3, c4, c5]
    // c - mid = 3


    // for (int i = 0; i <= tree->d; i++) {
    //     right->entries[i] = node->entries[mid + i + 1];
    //     right->children[i - 1] = node->children[mid + i];
    //     right->count++;
    // }

    // right->children[node->count - mid] = node->children[tree->d * 2 + 1];

    memmove(
        &right->entries[0],
        &node->entries[mid+1],
        tree->d * sizeof(node->entries[0])
    );
  
    memmove(
        &right->children[0],
        &node->children[mid+1],
        (tree->d + 1) * sizeof(node->children[0])
    );

    // if (!node->is_leaf) {
    //     assert(node->children[tree->d * 2 + 1] != NULL);
    // }

    // memmove(
    //     &right->entries[0],
    //     &node->entries[mid+1],
    //     tree->d * sizeof(node->entries[0])
    // );

    // memmove(
    //     &right->children[0],
    //     &node->children[mid+1],
    //     tree->d * sizeof(node->children[0])
    // );

    node->count = tree->d;
    right->count = tree->d;  

    if (!node->is_leaf) right->is_leaf = false;

    //root is being split
    if (parent == NULL) { 
        btree_dump(tree);
        printf("splitting root at %d\n", mid_entry->key);

        btree_node_t* new_root = btree_make_node(tree);
        new_root->count = 1;
        new_root->entries[0] = *mid_entry;
        new_root->children[0] = node;
        new_root->children[1] = right;
        new_root->is_leaf = false;
        
        tree->root = new_root;
    } else {
        assert(parent != NULL);

        btree_dump(tree);

        printf("splitting node %d at key %d\n", node->gen, mid_entry->key);

        int insert_at = 0;

        for (int i = 0; i < parent->count; i++) {
            if (mid_entry->key < parent->entries[i].key) {
                insert_at = i;
                break;
            } else {
                insert_at++;
            }
        }

        if (insert_at < parent->count) {
            memmove(
                &parent->children[insert_at + 2],
                &parent->children[insert_at + 1],
                (parent->count - insert_at) * sizeof(parent->children[0])
            );

            memmove(
                &parent->entries[insert_at + 1],
                &parent->entries[insert_at],
                (parent->count - insert_at) * sizeof(parent->entries[0])
            );
        }

        parent->entries[insert_at] = *mid_entry;
        parent->children[insert_at] = node;
        parent->children[insert_at + 1] = right;

        assert(node->count == tree->d);
        assert(right->count == tree->d);

        parent->count++;
        parent->is_leaf = false;
    }

    return true;
}

bool btree_exists(const btree_t* tree, btree_key_t key) {
    return btree_find(tree, key) != NULL;
}

bool btree_insert(btree_t* tree, btree_key_t key, void* data) {
    assert(tree != NULL);

    if (btree_exists(tree, key)) return false;

    btree_node_t* node = tree->root;
    
    static btree_node_t* path_stack[128] = {0};

    int path_length = 0;

    //find leaf node
    while (node && !node->is_leaf) {
        for (int i = 0; i <= node->count; i++) {
            btree_node_t* parent = node;

            if (i >= node->count) {
                node = node->children[i];

                printf("lvl %d: entering rightmost child\n", path_length);
            } else if (key < node->entries[i].key) {
                printf("lvl %d: entering child with key %d < %d", path_length, key, node->entries[i].key);

                node = node->children[i];
            } else {
                continue;
            }

            path_stack[path_length] = parent;
            path_length++;
            break;
        }
    }

    int insert_at = 0;

    for (int i = 0; i < node->count; i++) {
        if (key < node->entries[i].key) {
            insert_at = i;
            break;
        } else {
            insert_at++;
        }
    }
    //[1 .. .. ..]
    //[.. 1 .. ..]
    //[1  2 .. ..]

    if (insert_at < node->count) {
        memmove(
            &node->entries[insert_at + 1],
            &node->entries[insert_at],
            (node->count - insert_at) * sizeof(node->entries[0])
        );
    }

    node->entries[insert_at].data = data;
    node->entries[insert_at].key = key;

    node->count++;

    if (path_length > 0) {
        btree_node_t* to_split = node;
        btree_node_t* split_parent = path_stack[path_length - 1];

        while (path_length > 0) {
            if (btree_check_and_split(tree, to_split, split_parent)) {
                to_split = split_parent;
                split_parent = path_stack[path_length - 1];
                path_length--;
            } else {
                //no splitting happened. we are sure parents are okay
                break;
            }
        }
    }

    btree_check_and_split(tree, tree->root, NULL); //root

    tree->keys_in_use++;

    return true;
}

size_t btree_size(const btree_t* tree) {
    assert(tree != NULL);
    return tree->keys_in_use;
}

int btree_height(const btree_t* tree) {
    assert(tree != NULL);
    return 1;
}

void btree_range(const btree_t* tree, btree_key_t lo, btree_key_t hi,
                 btree_visit_fn fn, void* ctx) {

                 }


bool btree_check(const btree_t* tree) {
    return true;
}

size_t btree_mem_total_usage(const btree_t* tree) {
    assert(tree != NULL);
    return tree->mem_usage;
}

/* ---- debug dump ---------------------------------------------------------- */

#define BTREE_DUMP_MAX_DEPTH 20 /* guards against cycles in a broken tree */

static void btree_dump_node(const btree_t* tree, const btree_node_t* node,
                            char* prefix, size_t prefix_len, bool is_last,
                            int child_idx, int depth) {
    printf("%s%s", prefix, depth == 0 ? "" : (is_last ? "└── " : "├── "));

    if (depth > 0) printf("c%d: ", child_idx);

    if (node == NULL) {
        printf("(null)\n");
        return;
    }

    if (depth >= BTREE_DUMP_MAX_DEPTH) {
        printf("... (max depth %d reached, cycle?)\n", BTREE_DUMP_MAX_DEPTH);
        return;
    }

    /* never read past the allocated entries, even if count is corrupted */
    int n = node->count;
    if (n < 0) n = 0;
    if (n > BTREE_KEYS_CAPACITY(tree)) n = BTREE_KEYS_CAPACITY(tree);

    printf("[");
    for (int i = 0; i < n; i++) {
        printf("%s%u", i ? " " : "", (unsigned) node->entries[i].key);
    }
    printf("]  n=%d %s gen %d", node->count, node->is_leaf ? "leaf" : "internal", node->gen);

    if (node->count > BTREE_MAX_KEYS(tree)) printf("  !OVERFLOW(>%d)", BTREE_MAX_KEYS(tree));
    if (depth > 0 && node->count < tree->d) printf("  !UNDERFLOW(<%d)", tree->d);
    printf("\n");

    if (node->is_leaf) return;

    /* extend the prefix for this node's children */
    const char* ext = depth == 0 ? "" : (is_last ? "    " : "│   ");
    size_t ext_len = strlen(ext);
    memcpy(prefix + prefix_len, ext, ext_len + 1);

    for (int i = 0; i <= n; i++) {
        btree_dump_node(tree, node->children[i], prefix, prefix_len + ext_len,
                        i == n, i, depth + 1);
    }

    prefix[prefix_len] = '\0';
}

void btree_dump(const btree_t* tree) {
    assert(tree != NULL);

    printf("===\nbtree d=%d keys=%zu mem=%zuB\n", tree->d, tree->keys_in_use, tree->mem_usage);

    /* each level adds at most 6 bytes ("│" is 3 bytes in UTF-8 + 3 spaces) */
    char prefix[BTREE_DUMP_MAX_DEPTH * 6 + 1] = {0};
    btree_dump_node(tree, tree->root, prefix, 0, true, 0, 0);
}
