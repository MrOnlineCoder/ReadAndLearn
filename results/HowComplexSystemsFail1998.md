# Quiz results: "How Complex Systems Fail" (Cook, 1998)

**Date:** 2026-12-29
**Rounds:** 4, from broad to specific
**Verdict:** Good understanding. Applies the paper to software incidents and questions its limits. The main gap is latent failures and degraded mode (points 4 and 5), which were missing where they mattered most.

Numbers in parentheses are the points of the paper.

## Questions asked

### Round 1: the big picture
1. How complex systems fail, in 3-5 sentences. ✅ (layered defenses not mentioned)
2. How a system can be full of flaws and still succeed. Mostly (named human operators, missed redundancy and defenses).
3. What Cook would say about a "root cause: engineer" postmortem. ✅ (didn't explain why the other options are wrong)

### Round 2: people and judgment
4. What could go wrong with automating the check. ✅ (the trade of frequent small failures for rare large ones not mentioned)
5. Same restart, two outcomes. Mostly (missed that the successful restart was a gamble too).
6. "Reliability first" vs. "ship on Friday". ✅ (didn't say the decision would be labeled an "error" or "violation")

### Round 3: safety and applying the ideas
7. The CTO who bought safety. ✅
8. A quiet year and cutting on-call and drills. ✅ (latent failures and near misses not mentioned)
9. Payment service postmortem. Skipped, answered in round 4.
10. Where the argument is weakest. ✅

### Round 4: final round
9. Payment service postmortem, second try. Mostly (latent failures and degraded mode missing; improvements not compared with "two reviewers").
11. Is "root cause: disk failure" acceptable? ✅ Best answer of the quiz.

## Strong points
- Accidents need several contributors together, so a single root cause is misleading (3, 7).
- Hindsight bias, the producer/defender dual role, and ambiguity resolved at the sharp end (8, 9, 11).
- Safety as a dynamic property of the whole system that can't be bought (16).
- Treats on-call and drills as components of the system, so removing them is a change (14).
- Own insight: a "root cause" is a stopping rule that depends on the company and its domain. This is close to Cook's "social, cultural need" (7).

## Weak points (explained during the quiz)
- **Latent failures and degraded mode (4, 5).** The broken replica and muted alert were latent failures, and the service ran degraded for weeks before the outage. Likewise, a quiet year doesn't mean there are few flaws.
- **Why one flaw is usually harmless (2, 3, 5).** Not because complexity hides it, but because it is insufficient alone and defenses and redundancy absorb it.
- **Successful outcomes are gambles too (10).** Praise based on outcome is as biased as blame.
- **Remedies add complexity (15).** Fits "add an approval step" better than point 14.
- **Experience with failure (18).** It is about sensing the "edge of the envelope", not only about having incidents and writing action items.
- **Deeper vs. wider.** Splitting a cause further leads to an endless chain. Cook's view is about which conditions had to be present together.

## Recommendations
- Re-read points 4, 5, 10 and 15.
- Practice: take a public postmortem and list its latent failures, defenses, sharp-end decisions and signs of hindsight bias.
- When proposing an action item, ask whether it restores a defense or only adds a step, and what new failure it could introduce.
- Next steps: "A Tale of Two Stories" (Cook, Woods and Miller, 1998), from the paper's own list of other materials.
