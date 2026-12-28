---
name: quiz
description: Quiz user on an article or concept to make sure he understands it well
---

Interview the user until there is enough evidence that he understands the topic asked about.
Assume `CURRENT` topic to be the target one.

Work the interview in **rounds**, from most broad to most specific, up to 5 (you can reduce the amount of rounds if needed).

Format a round like so:

```
❓ **Q1** - **<question title>**: <question body, might be multiple paragraphs, including multiple choices>

---

❓ **Q2** - **<question title>**: <question body, might be multiple paragraphs, including multiple choices>

```

If user asks you to "Pause quiz", save all last questions as-is into file `CURRENT_QUIZ_ROUND` and also compact (summarize) existing conversation (user answers, questions, problems) into CURRENT_QUIZ_CONTEXT.
Restore it later as-is when asked to "resume quiz", use CURRENT_QUIZ_CONTEXT if available.
You do not need to keep CURRENT_QUIZ_CONTEXT up-to-date unless user asks you to.

If user asks you to "end quiz" do the following:
1. Summarize the results of quiz, asked questions, user weak and strong points.
2. Save it as `results/<article_id>.md`. Determine article_id based on the article title or filename, keep it just as useful identifier.
3. Clear CURRENT_QUIZ_CONTEXT and CURRENT_QUIZ_ROUND files.