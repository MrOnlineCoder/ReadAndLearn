# Quiz results: "The Ubiquitous B-Tree" (Comer, 1979)

**Date:** 2026-12-16
**Rounds:** 5, from broad to specific
**Verdict:** Understands the paper. Early on, the concepts were right but the exact mechanics slipped. By Round 5 all mechanics answers were correct.

## Questions asked

### Round 1: fundamentals
1. Why use B-trees for secondary storage instead of ISAM or binary search trees? What cost do they minimize?
2. Definition of a B-tree of order d: key counts, the root exception, leaf level, why "half full".
3. Height for d = 100, n = 1M, and the number of disk accesses.
4. B*-tree vs. B⁺-tree.

### Round 2: operations
1. Insert 12 into d = 2 tree `[20] → [5,10,15,18] [25,30]`.
2. Deletion: redistribution vs. concatenation; deleting from an internal node.
3. B⁺-tree search: can it stop at an index match?
4. Order from page size (skipped).

### Round 3: practice
1. Order from page size, B⁺ leaf vs. index capacity (skipped again; answer given).
2. Prefix B⁺-tree separator for "Cookiemonster" | "Cotton".
3. Virtual B-trees, LRU, which nodes to cache, reads with levels 1–2 cached.
4. Concurrency: root lock, safe nodes, readers vs. updaters.

### Round 4: design trade-offs
1. Top-down splitting (Guibas & Sedgewick): benefit and cost.
2. B⁺ deletion when the key also appears as a separator.
3. "Make nodes 1 MB": choosing d / node size.
4. Sequential (monotonic) inserts and leaf utilization.

### Round 5: re-checking weak spots
1. Split: insert 55 into `[30] → [10,20] [40,50,60,70]`. ✅
2. Shortest separator for "database" | "datum". ✅ (`"datu"`)
3. Delete 50 from `[30] → [10,20,25] [40,50]`. ✅ (redistribution: `[25] → [10,20] [30,40]`)

## Strong points
- Good intuition about the overall structure: balanced tree, all leaves on one level, changes travel up the tree.
- B⁺-tree idea: keys in leaves, linked sequence set, and that index separators can survive deletion.
- Buffering and caching: knows to keep the root and upper levels in memory; answered the cached-lookup cost correctly.
- Concurrency: safe-node conditions (not full for insert, more than d keys for delete), why a root lock serializes everything, why top-down splitting simplifies locking.
- Healthy skepticism: rightly questioned the underspecified node-size question; "depends on the hardware" is the correct principle.

## Weak points (corrected during the quiz)
- **Mixing I/O cost with CPU cost.** At first counted "3 × d operations" instead of about 3 disk reads plus about log₂(2d) comparisons in memory per node. The whole paper is about minimizing disk accesses.
- **Exact split mechanics.** Round 2 picked the wrong median and broke the search invariant. Rule: insert first, then split the 2d+1 keys into d, the median, d. Fixed in Round 5.
- **Separator invariant `left < s ≤ right`.** Broken twice: the split in Round 2 and the prefix separators in Round 3 ("Co"/"Coa" < "Cookiemonster"; correct answer "Cot"). Fixed in Round 5.
- **Underflow mechanics.** Redistribution goes *through the parent* (a rotation). Concatenation pulls the separator down, and the parent can underflow in turn. Fixed in Round 5.
- **Deleting from an internal node of a plain B-tree:** replace the key with its successor or predecessor from a leaf, then delete from the leaf. The first answer, about "dangling pointers", was wrong.
- **Mixed conventions:** Comer's order d (d..2d keys) vs. Knuth's order (maximum number of children).
- **Quantitative reasoning skipped:** the page-size/order calculation was skipped twice (4 KB / 24 B ≈ 170 entries, so d ≈ 85; a B⁺ leaf with 200 B records holds about 18 entries while index fanout stays about 170).
- **Trade-off answers were vague at first:** the cost of top-down splitting is lower storage use and longer access time, not "memory operations". For sequential inserts, the problem is leaves stuck about 50% full, fixed by an uneven split at the rightmost leaf. Caching the rightmost leaf is a separate optimization that saves time, not space.

## Recommendations
- Always write out the tree before and after an operation, and check every separator against `left < s ≤ right`.
- Do the numbers: fanout from page size, height, I/O count.
- Next steps: Bayer & McCreight (1972) or Bayer & Schkolnick (1977) on concurrency; compare B-trees with LSM-trees.
