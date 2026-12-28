# Quiz results: "The Slab Allocator: An Object-Caching Kernel Memory Allocator" (Bonwick, 1994)

**Date:** 2026-12-27
**Rounds:** 5, from broad to specific
**Verdict:** Good working understanding of object caching, the front/back end split, reclaiming and debugging. The clear gap is set associativity, which leaves the purpose of coloring unexplained. External fragmentation needs another look.

## Questions asked

### Round 1: the big picture
1. Which cost object caching removes. ✅
2. Cache, slab and buffer, and how many of each. Partial (counts missing).
3. Front end vs. back end, and what crosses between them. ✅
4. Who knows what: client vs. allocator; why private free lists are bad. ✅
5. External and internal fragmentation. Partial.

### Round 2: mechanisms
1. Slab size trade-off for 1500-byte objects. ✅ on waste in bytes and on huge slabs; the 12.5% part was unclear and explained.
2. What the slab refcount is for. ✅
3. Slab list order, and why partial slabs come before complete ones. Partial.
4. Small vs. large object layout. Mostly (large layout not described).
5. Finding the slab from a buffer address. Partial (guessed the hash lookup).

### Round 3: caches, state and reclaiming
1. Coloring by numbers: 304-byte objects. Mostly (number of colors skipped).
2. Why coloring matters. Unanswered.
3. Spot the bug: object freed in a non-constructed state. Mostly (missed `list` and the next caller as victim).
4. Why reaping keeps a 15-second working set. ✅ (reasoning explained further)
5. How often constructors and destructors run. ✅

### Round 4: hardware and edge cases
1. Why coloring matters, second try. Unanswered; explained.
2. 128-byte objects in 4096 - 32 bytes. ✅ (31 fit, 96 bytes left)
3. Allocator footprint and the TLB. ✅
4. `0xdeadbeef` with one changed word. Mostly (auditing not named).
5. Per-cache locks and 64 cores. ✅ on the direction (per-core caches).

### Round 5: apply it
1. Coloring for 1024-byte buffers with no spare space. Skipped.
2. Constructor vs. caller for `struct connection`. Mostly.
3. Reaping returns almost nothing after a spike. Partial.
4. When object caching doesn't help. ✅ on two of three.
5. Design a user-space slab allocator. Deferred to a separate implementation.

## Strong points
- Object caching: why it helps, and exact constructor/destructor counts.
- Why central reclaiming beats private free lists.
- Slab size arithmetic, and why large slabs are harder to reclaim.
- Destructor `ASSERT`s fire only when the slab is reclaimed.
- Footprint: one slab, one page, one TLB entry for small objects.
- Proposed per-core caches for lock contention, close to the paper's per-processor free lists.

## Weak points (explained during the quiz)
- **Set associativity and coloring.** Objects 512 bytes apart put their hot 48 bytes in the same few sets, so only about 9% of the cache is usable. Coloring shifts each slab's start so the hot fields spread over more sets. Calculated correctly in the Drepper quiz, but not retained.
- **External fragmentation.** Here it means unused buffers on the free list, not splitting. One live object pins its whole slab. After a spike, survivors spread over many slabs stop reaping, and larger slabs make that worse.
- **Terminology.** "Empty" = all buffers allocated, "complete" = all buffers free (reclaimable).
- **Constructor rule.** Only state that is back to the same value at free belongs there. Zeroing a data buffer or `client_ip` in the constructor helps only once.
- **Finding the slab.** Small objects: round down to the page, `kmem_slab` is at its end. Large objects: hash table from buffer to bufctl.
- **Freeing a dirty object.** The victim is the next caller to get the buffer.

## Recommendations
- Work through set associativity with a tiny 4-set cache, then answer Round 5 question 1 again.
- Re-read §3.2 (fragmentation, slab layout) and §4.1 to §4.3 (address distribution, coloring).
- Practice: implement a user-space slab allocator in `src/`. Version 1: one cache, one-page slabs, embedded metadata, constructor/destructor. Later: coloring, large objects, reaping, per-thread free lists.
- Next steps: "Magazines and Vmem" (Bonwick and Adams, 2001) extends this design to many CPUs.
