# Quiz results: "What Every Programmer Should Know About Memory" (Drepper, 2007)

**Date:** 2026-12-26
**Rounds:** 5, from broad to specific
**Verdict:** Good working understanding. Data layout, locality and bandwidth are solid, and NUMA first touch went from missed to applied unprompted. Shared cache contention, VIPT and confirming causes by measurement need another look.

## Questions asked

### Round 1: the big picture
1. SRAM vs. DRAM cells, and why main memory isn't SRAM. Partial.
2. Which program properties make caches work. Partial.
3. Row vs. column traversal of a matrix. ✅
4. Why 8 lock-free threads may not scale, and how to check. Partial.
5. Worst-case memory accesses for one read. Partial.

### Round 2: mechanisms
1. `counters[id]++` from 8 threads (false sharing). ✅
2. Sets, offset and index bits; 9 addresses 4096 bytes apart. Not known; explained.
3. MESI states over four steps, and which needs an RFO. Nearly (one wrong state).
4. Sequential plateaus vs. the random walk graph. Partial.
5. Sequential vs. random DRAM reads without caches. ✅

### Round 3: applying it
1. Associativity re-check: 48 KB, 12-way, address `0x12345`. ✅ (matrix part skipped)
2. Why MESI has the E state. Partial.
3. TLB reach with 4 KB and 2 MB pages. ✅ (6 MB and 3 GB)
4. Naive matrix multiplication: two fixes and their costs. Partial (one fix).
5. Struct layout for a loop summing one field. ✅

### Round 4: deeper reasoning
1. Fixing matrix multiplication without transposing. Partial.
2. NUMA: main thread zeroes 64 GB, workers are slow. Missed.
3. Diagnosing three scaling problems. Partial (A and B right, C missed, no experiments).
4. Atomic add vs. a CAS loop under contention. Partial.
5. Why L1d index + offset bits equal the page offset (VIPT). Missed.

### Round 5: final round
1. Randomly read 50 GB table on two sockets. ✅
2. VIPT size limits. Skipped; answer given.
3. Block size for a 48 KB L1d. Partial (sized for one tile, not three).
4. Eight threads scanning 10 MB each with a 32 MB L3. Partial (right tipping point, no fixes).
5. Design: total price per customer over 100 GB on two sockets. Good, with one major gap.

## Strong points
- Data layout: row-major traversal, struct of arrays, and when it is worse than array of structs.
- False sharing: recognised from code, with a valid fix (thread-local data).
- DRAM row behaviour: open rows avoid repeated RAS and precharge.
- Set associativity: unknown in Round 2, calculated correctly in Round 3.
- NUMA first touch: missed in Round 4, correct in Round 5, then used unprompted in the final design.
- Bandwidth: recognised the shared memory bus as a scaling limit from the start.

## Weak points (explained during the quiz)
- **Shared L3 contention.** Working sets that fit alone can evict each other. Missed in Round 4, and again in the final design: a hashmap for 1M customers is about 32 MB per thread, so most updates may go to DRAM. Fix: partition by customer so each group's totals fit in L2.
- **VIPT.** L1 can pick the set before the TLB answers because index + offset bits fit within the page offset. So max L1 size = page size × ways (4 KB × 8 = 32 KB, 16 KB × 8 = 128 KB).
- **Confirming a cause.** Experiments were left out in Rounds 1, 4 and 5. Examples: compare GB/s with STREAM, use `perf c2c` for line sharing, shrink the working set to test for L3 contention, check GB/s per memory controller for NUMA.
- **Atomics.** Contended atomics scale badly because the line must be exclusively owned and bounces between cores. Use per-thread counters and sum them. A merge done by one thread needs no atomics.
- **MESI details.** After a write the state is M (dirty), not E (clean). E exists so that read-then-write on unshared data needs no bus message.
- **Fixing matrix multiplication.** Alternatives to transposing: loop order `i, k, j`, or blocking. All three tiles must fit: `3 × B² × 8 ≤ 48 KB`, so B ≤ about 45.
- **Fundamentals to tighten:** why DRAM is slow (weak charge, sense amplifiers, destructive reads, refresh); naming spatial vs. temporal locality; line fill vs. prefetching; a page walk is 4 reads + 1 data read; TLB misses contribute to the random walk's cost.
- **Numbers often left out** until prompted: useful fraction of a line (8 / 64 = 12.5%), access counts, per-thread table size.

## Recommendations
- For any design, first estimate each working set per thread and compare it with L2, the thread's share of L3, and TLB reach.
- For every suspected cause, name one measurement that could prove it wrong.
- Re-read §3.3 (associativity, multi-threaded caches), §6.2 (blocking) and §6.4 (concurrency).
- Practice: implement naive, `i, k, j` and blocked matrix multiplication, and compare timings. Then reproduce the false sharing example with and without padding.
- Next steps: "The Slab Allocator" (Bonwick, 1994), already in the reading list, applies cache-aware layout to a real kernel allocator.
