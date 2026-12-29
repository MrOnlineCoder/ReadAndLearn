/*
 * Black-box tests for slab.h: only the public functions are used, never the
 * fields of slab_cache_t.
 *
 * Slab behaviour is observed through the constructor and destructor. The
 * constructor runs for every buffer when a slab is created, so the first
 * allocation reveals how many buffers a slab has, and the order of constructor
 * calls reveals which slab each buffer belongs to.
 *
 * Tests go from simple to advanced and stop at the first failure.
 */
#define _DEFAULT_SOURCE /* sysconf() on Linux with -std=c11 */
#include "slab.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("FAILED\n  %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

#define OBJ_SIZE  100
#define MAX_OBJS  4096
#define READY     0xA5 /* every byte of a constructed object */

#define OS_PAGE_SIZE (16*1024)

void* slab_on_request_page(void) {
    return aligned_alloc(OS_PAGE_SIZE, OS_PAGE_SIZE);
} 

void slab_on_release_page(void* page) {
    free(page);
}

static void*  built[MAX_OBJS]; /* constructed buffers, in constructor order */
static size_t ctor_calls;
static size_t dtor_calls;

static bool filled_with(const void* obj, int byte, size_t size) {
    const unsigned char* p = obj;
    for (size_t i = 0; i < size; i++)
        if (p[i] != byte) return false;
    return true;
}

static void ctor(void* obj, size_t size) {
    CHECK(size == OBJ_SIZE);
    CHECK(ctor_calls < MAX_OBJS);
    memset(obj, READY, size);
    built[ctor_calls++] = obj;
}

static void dtor(void* obj, size_t size) {
    CHECK(size == OBJ_SIZE);
    CHECK(filled_with(obj, READY, size)); /* still in its constructed state */
    dtor_calls++;
}

static void init_tracked(slab_cache_t* cache) {
    ctor_calls = dtor_calls = 0;
    CHECK(slab_cache_init(cache, "tracked", OBJ_SIZE, 0, ctor, dtor));
}

/* Allocates one object, then returns how many buffers its slab holds. */
static size_t first_alloc(slab_cache_t* cache, void** obj) {
    *obj = slab_cache_allocate(cache);
    CHECK(*obj != NULL);
    return ctor_calls;
}

static void test_init_checks_size(void) {
    slab_cache_t cache;
    size_t limit = (size_t)sysconf(_SC_PAGESIZE) / 8;

    CHECK(!slab_cache_init(&cache, "zero", 0, 0, NULL, NULL));
    CHECK(!slab_cache_init(&cache, "too big", limit, 0, NULL, NULL));

    CHECK(slab_cache_init(&cache, "biggest", limit - 1, 0, NULL, NULL));
    slab_cache_destroy(&cache); /* a cache that was never used */
}

/* Buffers are aligned, and writing all of one never changes another. */
static void test_buffers_are_separate(void) {
    static const size_t sizes[]  = {1, 8, 24, 100, 500};
    static const int    aligns[] = {0, 8, 64};
    enum { COUNT = 1000 };
    static unsigned char* objs[COUNT];

    for (size_t s = 0; s < sizeof sizes / sizeof *sizes; s++) {
        for (size_t a = 0; a < sizeof aligns / sizeof *aligns; a++) {
            size_t align = aligns[a] ? (size_t)aligns[a] : _Alignof(max_align_t);
            slab_cache_t cache;
            CHECK(slab_cache_init(&cache, "plain", sizes[s], aligns[a], NULL, NULL));

            for (int i = 0; i < COUNT; i++) {
                objs[i] = slab_cache_allocate(&cache);
                CHECK(objs[i] != NULL);
                CHECK((uintptr_t)objs[i] % align == 0);
                memset(objs[i], i % 251, sizes[s]);
            }
            for (int i = 0; i < COUNT; i++)
                CHECK(filled_with(objs[i], i % 251, sizes[s]));

            for (int i = 0; i < COUNT; i++) slab_cache_free(&cache, objs[i]);
            slab_cache_destroy(&cache);
        }
    }
}

/* Object caching: the constructor runs per slab, not per allocation. */
static void test_objects_stay_constructed(void) {
    slab_cache_t cache;
    void* obj;
    init_tracked(&cache);

    size_t per_slab = first_alloc(&cache, &obj);
    CHECK(per_slab > 1);
    CHECK(filled_with(obj, READY, OBJ_SIZE));
    slab_cache_free(&cache, obj);

    for (int i = 0; i < 1000; i++) {
        obj = slab_cache_allocate(&cache);
        CHECK(obj != NULL);
        CHECK(filled_with(obj, READY, OBJ_SIZE));
        memset(obj, 0, OBJ_SIZE);     /* use it... */
        memset(obj, READY, OBJ_SIZE); /* ...and restore it before freeing */
        slab_cache_free(&cache, obj);
    }
    CHECK(ctor_calls == per_slab);
    CHECK(dtor_calls == 0);

    slab_cache_destroy(&cache);
    CHECK(dtor_calls == ctor_calls);
}

/* A slab is used up before a new one is made, and freed buffers are reused. */
static void test_grows_only_when_full(void) {
    static void* objs[MAX_OBJS];
    slab_cache_t cache;
    init_tracked(&cache);

    size_t per_slab = first_alloc(&cache, &objs[0]);
    for (size_t i = 1; i < per_slab; i++) CHECK((objs[i] = slab_cache_allocate(&cache)));
    CHECK(ctor_calls == per_slab);

    CHECK((objs[per_slab] = slab_cache_allocate(&cache)));
    CHECK(ctor_calls == 2 * per_slab);

    for (size_t i = per_slab + 1; i < 2 * per_slab; i++) CHECK((objs[i] = slab_cache_allocate(&cache)));
    slab_cache_free(&cache, objs[0]); /* the first slab was full until now */
    CHECK(slab_cache_allocate(&cache) == objs[0]);
    CHECK(ctor_calls == 2 * per_slab);

    for (size_t i = 0; i < 2 * per_slab; i++) slab_cache_free(&cache, objs[i]);
    slab_cache_destroy(&cache);
    CHECK(dtor_calls == ctor_calls);
}

/* Only slabs without live objects are reclaimed. */
static void test_reap(void) {
    static void* objs[MAX_OBJS];
    slab_cache_t cache;
    init_tracked(&cache);
    CHECK(slab_cache_reap(&cache) == 0);

    size_t per_slab = first_alloc(&cache, &objs[0]);
    size_t total = 3 * per_slab;
    CHECK(total <= MAX_OBJS);
    for (size_t i = 1; i < total; i++) CHECK((objs[i] = slab_cache_allocate(&cache)));
    CHECK(slab_cache_reap(&cache) == 0); /* every slab is in use */

    void* survivor = objs[per_slab];
    memset(survivor, 0x42, OBJ_SIZE);
    for (size_t i = 0; i < total; i++)
        if (objs[i] != survivor) slab_cache_free(&cache, objs[i]);

    CHECK(slab_cache_reap(&cache) >= 2);
    CHECK(dtor_calls == 2 * per_slab); /* the survivor pins its whole slab */
    CHECK(filled_with(survivor, 0x42, OBJ_SIZE));
    CHECK(slab_cache_reap(&cache) == 0);

    memset(survivor, READY, OBJ_SIZE);
    slab_cache_free(&cache, survivor);
    CHECK(slab_cache_reap(&cache) >= 1);
    CHECK(dtor_calls == ctor_calls);

    void* obj = slab_cache_allocate(&cache); /* the cache is still usable */
    CHECK(obj != NULL);
    CHECK(filled_with(obj, READY, OBJ_SIZE));
    slab_cache_free(&cache, obj);
    slab_cache_destroy(&cache);
    CHECK(dtor_calls == ctor_calls);
}

/* Paper, section 3.4: complete slabs are not broken up while a partial one exists. */
static void test_prefers_partial_slab(void) {
    /* Try each slab as the partial one, so list order cannot pass by luck. */
    for (size_t partial = 0; partial < 3; partial++) {
        slab_cache_t cache;
        void* obj;
        init_tracked(&cache);

        size_t per_slab = first_alloc(&cache, &obj);
        size_t total = 3 * per_slab;
        CHECK(total <= MAX_OBJS);
        for (size_t i = 1; i < total; i++) CHECK(slab_cache_allocate(&cache));
        CHECK(ctor_calls == total);

        /* All are allocated, and built[] groups them by slab. Free everything
         * except one object of the partial slab. */
        size_t kept = partial * per_slab;
        for (size_t i = 0; i < total; i++)
            if (i != kept) slab_cache_free(&cache, built[i]);

        obj = slab_cache_allocate(&cache);
        CHECK(obj != NULL);
        CHECK(slab_cache_reap(&cache) >= 2);
        CHECK(dtor_calls == 2 * per_slab); /* both complete slabs were left alone */

        slab_cache_free(&cache, obj);
        slab_cache_free(&cache, built[kept]);
        slab_cache_destroy(&cache);
        CHECK(dtor_calls == ctor_calls);
    }
}

#define RUN(test)                     \
    do {                              \
        printf("%-32s", #test);       \
        fflush(stdout);               \
        test();                       \
        printf("ok\n");               \
    } while (0)

int main(void) {
    RUN(test_init_checks_size);
    RUN(test_buffers_are_separate);
    RUN(test_objects_stay_constructed);
    RUN(test_grows_only_when_full);
    RUN(test_reap);
    RUN(test_prefers_partial_slab);
    printf("all tests passed\n");
    return 0;
}


typedef struct {
    char data[128];
} test_obj;

int simple_main(void) {
    slab_cache_t cache;
    if (!slab_cache_init(&cache, "debug", sizeof(test_obj), 0, NULL, NULL)) {
        printf("failed to init cache\n");
        return 1;
    } 

    test_obj* obj1 = (test_obj*) slab_cache_allocate(&cache);
    test_obj* obj2 = (test_obj*) slab_cache_allocate(&cache);

    printf("obj1 = %p\n", obj1);
    printf("obj2 = %p\n", obj2);

    slab_cache_free(&cache, obj1);
    slab_cache_free(&cache, obj2);

    test_obj* obj3 = (test_obj*) slab_cache_allocate(&cache);

    printf("obj3 = %p\n", obj3);

    slab_cache_free(&cache, obj3);

    slab_cache_reap(&cache);

    slab_cache_destroy(&cache);
}