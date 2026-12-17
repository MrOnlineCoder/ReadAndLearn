#include "btree.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <memory.h>

#define BTREE_MAX_KEYS(t) (t->d * 2)
#define BTREE_MAX_CHILDREN(t) (t->d * 2 + 1)

#define BTREE_KEYS_CAPACITY(t) (BTREE_MAX_KEYS(t) + 1) //for easier insertion, we allow 1 more key to be present before splitting for easier sort
#define BTREE_CHILDREN_CAPACITY(t) (BTREE_MAX_CHILDREN(t) + 1)

typedef struct btree_node {
    btree_entry_t* entries;
    struct btree_node** children; //+1 from entries count, +1 for insert buffer

    int count; //keys count!
    bool is_leaf;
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

    node->count = 0;
    node->children = calloc(BTREE_CHILDREN_CAPACITY(tree), sizeof(btree_node_t*));
    node->entries = calloc(BTREE_KEYS_CAPACITY(tree), sizeof(btree_entry_t));
    node->is_leaf = true;
    
    tree->mem_usage += btree_get_node_memory_footprint(tree);

    return node;
}

static void btree_free_node(btree_t* tree, btree_node_t* node) {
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
        for (int i = 0; i < node->count; i++) {
            const btree_entry_t* ent = &node->entries[i];

            if (ent->key == key) {
                return ent;
            }

            if (ent->key < key) {
                node = node->children[i];
                break;
            }
        }

        //rightmost children (k_n, +infinity)
        if (!node->is_leaf && node->children[node->count]) {
            node = node->children[node->count];
        } else {
            node = NULL; //leaf node and not found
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
    // c - mid = 3
    for (int i = 0; i < node->count - mid; i++) {
        right->entries[i] = node->entries[mid + i + 1];
        right->count++;
    }

    node->count = tree->d;

    //root is being split
    if (parent == NULL) { 
        btree_node_t* new_root = btree_make_node(tree);
        new_root->count = 1;
        new_root->entries[0] = *mid_entry;
        new_root->children[0] = node;
        new_root->children[1] = right;
        
        tree->root = new_root;
    } else {
        assert(parent != NULL);

        int insert_at = 0;

        for (int i = 0; i < parent->count; i++) {
            if (mid_entry->key < parent->entries[i].key) {
                insert_at = i;
                break;
            }
        }

        memmove(
            &parent->children[insert_at + 2],
            &parent->children[insert_at + 1],
            (parent->count - insert_at) * sizeof(parent->children[0])
        );

        memmove(
            &parent->entries[insert_at + 1],
            &parent->entries[insert_at],
            (parent->count - insert_at) * sizeof(parent->children[0])
        );

        parent->entries[insert_at] = *mid_entry;
        parent->children[insert_at + 1] = right;

        assert(node->count == tree->d);
        assert(right->count == tree->d);

        parent->count++;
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

            if (i == node->count) {
                node = node->children[i];
            } else if (node->entries[i].key < key) {
                node = node->children[i];
            } else {
                continue;
            }

            path_stack[path_length] = parent;
            path_length++;
        }
    }

    int insert_at = 0;

    for (int i = 0; i < node->count; i++) {
        if (key < node->entries[i].key) {
            insert_at = i;
            break;
        }
    }

    memmove(
        &node->entries[insert_at + 1],
        &node->entries[insert_at],
        (node->count - insert_at) * sizeof(node->entries[0])
    );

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
            } else {
                //no splitting happened. we are sure parents are okay
                break;
            }
        }
    } else {
        btree_check_and_split(tree, node, NULL); //root
    }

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