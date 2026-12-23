#include "btree.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>

int main(int argc, char** argv) {
    btree_t* t = btree_init(2);

    printf("empty: keys = %zu, sz = %zu\n", btree_size(t), btree_mem_total_usage(t));
    assert(!btree_find(t, 1));

    btree_insert(t, 1, NULL);
    btree_dump(t);

    printf("one: keys = %zu, sz = %zu\n", btree_size(t), btree_mem_total_usage(t));
    assert(btree_find(t, 1) != NULL);
    assert(btree_find(t, 1)->key == 1);

    btree_insert(t, 2, NULL);
    btree_dump(t);

    btree_insert(t, 3, NULL);
    btree_dump(t);

    btree_insert(t, 4, NULL);
    btree_dump(t);

    printf("four: keys = %zu, sz = %zu, height = %d\n", btree_size(t), btree_mem_total_usage(t), btree_height(t));

    btree_insert(t, 5, NULL);

    printf("five: keys = %zu, sz = %zu\n", btree_size(t), btree_mem_total_usage(t));
    btree_dump(t);

    assert(btree_find(t, 1) != NULL);
    assert(btree_find(t, 2) != NULL);
    assert(btree_find(t, 5) != NULL);

    for (int i = 6; i <= 16; i++) {
        btree_insert(t, i, NULL);
        btree_dump(t);
        assert(btree_exists(t, i));
    }

    btree_insert(t, 17, NULL);

    btree_dump(t);

    printf("height = %d\n", btree_height(t));

    btree_destroy(t);
    
    return 0;
}