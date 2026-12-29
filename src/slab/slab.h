#ifndef SLAB_H
#define SLAB_H

#include <stdbool.h>
#include <stddef.h>

typedef struct slab slab_t;

typedef void (*slab_ctor_t)(void* obj, size_t size);
typedef void (*slab_dtor_t)(void* obj, size_t size);

typedef struct slab_cache {
    size_t obj_size; //size of singular object
    size_t buf_size; //size of object + alignment padding + freelist address
    int align;
    const char* name;
    slab_ctor_t ctor;
    slab_dtor_t dtor;
    int total_slabs;

    slab_t* head;
    slab_t* tail;
} slab_cache_t;


/**
 * These two functions must be implemented by user code and implement, respectively, request or release of a VM page
 * 
 * The page must be aligned to address of it's size (4KB on a 4KB address for example).
 * Return NULL on allocation is there is an error
 */
extern void* slab_on_request_page(void);

extern void slab_on_release_page(void* page); 

/**
 * Initializes a Slab-based cache.
 * 
 * @param cache pointer to already allocated slab_cache_t struct (up to caller decision)
 * @param name name of cache or objects, for debugging purposes
 * @param size size of each object (must be less than 1/8 of page)
 * @param align alignment for the objects, pass 0 for max_align_t as default
 * @param ctor constructor for the object (NULL if not needed)
 * @param dtor destructor for the object (NULL if not needed)
 * 
 * @return true if initialized, false if error occurred
 */
bool slab_cache_init(slab_cache_t* cache, const char* name, size_t size, int align, slab_ctor_t ctor, slab_dtor_t dtor);

/**
 * Allocates a single object inside given cache
 * 
 * @param cache previously initialized cache
 * @return pointer of the object buffer, or NULL if error
 */
void* slab_cache_allocate(slab_cache_t* cache);

/**
 * Frees a single object inside given cache
 * 
 * @param cache previously initialized cache
 * @param obj address of the object to free
 */
void slab_cache_free(slab_cache_t* cache, void* obj);

/**
 * Destroys given cache and all slabs in it.
 * Freeing objects still in use is the responsibility of the caller.
 * 
 * @param cache previously initialized cache
 */
void slab_cache_destroy(slab_cache_t* cache);

/**
 * Reaps (unclaims) slabs that are complete and have no objects in use
 * 
 * @param cache previously initialized cache
 * @return amount of pages freed
 */
int slab_cache_reap(slab_cache_t* cache);

#endif