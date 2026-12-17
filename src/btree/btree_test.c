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

    printf("one: keys = %zu, sz = %zu\n", btree_size(t), btree_mem_total_usage(t));
    assert(btree_find(t, 1) != NULL);
    assert(btree_find(t, 1)->key == 1);

    btree_destroy(t);
    
    return 0;
}