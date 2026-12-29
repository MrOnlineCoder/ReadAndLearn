#include "slab.h"

#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define OS_PAGE_SIZE (16*1024)
#define SLAB_MAX_OBJECT_SIZE_RATIO 1/8
#define PAGE_TO_SLAB(x) (slab_t*) ((uint8_t*) (x) + OS_PAGE_SIZE - sizeof(slab_t))
#define SLAB_TO_PAGE(x) (void*) ((uint8_t*) x + sizeof(slab_t) - OS_PAGE_SIZE)

typedef struct slab {
    int refcount;
    struct slab* next;
    struct slab* prev;
    void* freelist;
} slab_t;

static bool is_pow2(int x){
    return x != 0 && (x & (x - 1)) == 0;
}

static void* request_page(void) {
    void* page = slab_on_request_page();

    printf("slab: requested page at %p\n", page);

    return page;
} 

static void release_page(void* page) {
    printf("slab: released page %p\n", page);
    slab_on_release_page(page);
    return;
}

static void** get_link_addr(void* obj, int obj_size) {
    return (void**) (
        (char*) obj + obj_size - sizeof(void*)
    );
}

static inline size_t get_slab_buffer_size(slab_cache_t* cache) {
    size_t base = cache->obj_size + sizeof(void*);

    size_t aligned = (base + cache->align - 1) & ~(cache->align - 1);

    return aligned;
}

static inline int get_slab_max_objects(slab_cache_t* cache) {
    return (OS_PAGE_SIZE - sizeof(slab_t)) / get_slab_buffer_size(cache);
}

static slab_t* new_slab(slab_cache_t* cache) {
    void* page = request_page();

    memset(page, 0, OS_PAGE_SIZE);

    slab_t* slab = PAGE_TO_SLAB(page);
    slab->refcount = 0;
    slab->prev = cache->tail;
    slab->next = cache->head;

    // char* ptr = page;

    int objs = 0;

    printf("slab: creating %d objects at page %p\n", get_slab_max_objects(cache), page);

    for (objs = 0; objs < get_slab_max_objects(cache); objs++) {
        char* ptr = (char*) page + objs * cache->buf_size;

        if (cache->ctor) {
            cache->ctor(ptr, cache->obj_size);
        }

        *get_link_addr(ptr, cache->buf_size) = objs == get_slab_max_objects(cache) - 1 ? NULL : ptr + cache->buf_size;

        // printf("slab: created object %d at %p, freelist pointed to %p\n", objs, ptr, *get_link_addr(ptr, cache->buf_size));
    }

    slab->freelist = page;

    printf("slab: new slab at page %p, objects = %d, slab = %p\n", page, objs, (void*) slab);

    cache->total_slabs++;

    return slab;
}

static void release_slab(slab_cache_t* cache, slab_t * s) {
    void* page = SLAB_TO_PAGE(s);

    for (int objs = 0; objs < get_slab_max_objects(cache); objs++) {
        char* ptr = (char*) page + objs * cache->buf_size;

        if (cache->dtor) {
            cache->dtor(ptr, cache->obj_size);
        }
    }

    release_page(page);

    cache->total_slabs--;
}

static inline void assert_cache(slab_cache_t* cache) {
    assert(cache != NULL);
    assert(cache->align > 0);
    assert(cache->obj_size > 0);
    assert(cache->buf_size >= cache->obj_size);
}

bool slab_cache_init(slab_cache_t* cache, const char* name, size_t size, int align, slab_ctor_t ctor, slab_dtor_t dtor) { 
    if (size <= 0 || size > (OS_PAGE_SIZE * SLAB_MAX_OBJECT_SIZE_RATIO - 1)) return false;
    if (align > 0 && !is_pow2(align)) return false;

    cache->align = align <= 0 ? sizeof(max_align_t) : align;
    cache->name = name ? name : "?";
    cache->obj_size = size;
    cache->ctor = ctor;
    cache->dtor = dtor;
    cache->buf_size = get_slab_buffer_size(cache);
    cache->total_slabs = 0;
    cache->head = NULL;
    cache->tail = NULL;
    printf("slab: created cache %s (size %d, align %d) with max objects per slab = %d\n", cache->name, cache->obj_size, cache->align, get_slab_max_objects(cache));
    return true;
}

static slab_t* find_partial_slab(slab_cache_t* cache) {
    slab_t* s = cache->head;

    while(s) {
        if (s->freelist && s->refcount > 0 && s->refcount < get_slab_max_objects(cache)) {
            return s;
        }

        if (s == cache->tail) break;

        s = s->next;
    }

    return NULL;
}

static void* take_object_from_slab(slab_cache_t* cache, slab_t* s) {
    assert(s->freelist);
    
    void* free_buf = s->freelist;
    s->refcount++;
    s->freelist = *get_link_addr(free_buf, cache->buf_size);
        
    return free_buf;
}

void* slab_cache_allocate(slab_cache_t* cache) { 
    assert_cache(cache);

    if (!cache->head) {
        cache->head = new_slab(cache);
        cache->tail = cache->head;

        cache->head->next = cache->tail;
        cache->head->prev = cache->head;
    }

    slab_t* partial = find_partial_slab(cache);

    if (partial) {
        return take_object_from_slab(cache, partial);
    }

    slab_t* s = cache->head;

    assert(s != NULL);

    while (s) {
        assert(s->next);
        assert(s->prev);

        if (s->freelist) {
            return take_object_from_slab(cache, s);
        }

        if (s == cache->tail) {
            break;
        }

        s = s->next;
    }

    printf("slab: no free slab found for object, requesting page\n");

    slab_t* ns = new_slab(cache);
    cache->tail->next = ns;
    cache->tail = ns;
    cache->head->prev = ns;

    ns->refcount++;
    void* free_buf = ns->freelist;
    ns->freelist = *get_link_addr(free_buf, cache->buf_size);

    return free_buf;
}

void slab_cache_free(slab_cache_t* cache, void* obj) {
    assert_cache(cache);

    slab_t* s = cache->head;

    while (s) {
        void* page = SLAB_TO_PAGE(s);

        const char* page_addr = (const char*) page;
        const char* slab_addr = (const char*) s;
        const char* obj_addr = (const char*) obj;
        
        if (page_addr <= obj_addr && obj_addr <= slab_addr) {
            s->refcount--;
            *get_link_addr(obj, cache->buf_size) = s->freelist;
            s->freelist = obj;
            // printf("slab: freed object from slab %p, freelist = %p, refcount = %d\n", s, s->freelist, s->refcount);
            return;
        }

        if (s == cache->tail) break;
        s = s->next;
    }

    printf("slab: object at %p was not found in any slab, possible double free\n", obj);
    assert(false); 
}

void slab_cache_destroy(slab_cache_t* cache) {
    slab_t* s = cache->head;
    while (s) {
        slab_t* next = s->next;

        release_slab(cache, s);

        if (s == cache->tail) break;

        s = next;
    }

    cache->align = 0;
    cache->obj_size = 0;
    cache->head = NULL;
    cache->tail = NULL;
    cache->total_slabs = 0;
}

int slab_cache_reap(slab_cache_t* cache) { 
    slab_t* s = cache->head;
    int freed = 0;
    while (s) {
        assert(s->refcount >= 0);
        assert(s->next && s->prev);

        if (s->refcount == 0) {
            if (cache->head == cache->tail && s == cache->head) {
                release_slab(cache, s);
                cache->head = NULL;
                cache->tail = NULL;
                freed++;
                printf("slab: last page reaped, cache empty now, reaped = %d\n", freed);
                return freed;
            }

            if (s->prev) s->prev->next = s->next;
            if (s->next) s->next->prev = s->prev;
            if (cache->head == s) cache->head = s->next;
            if (cache->tail == s) cache->tail = s->prev;
            release_slab(cache, s);
            s = cache->head;
            freed++;
            printf("slab: reaped slab %p, page released\n", s);
        } else {
            if (s == cache->tail) break;
            s = s->next;
        }
    }

    printf("slab: reaping freed %d pages\n", freed);

    return freed;
}