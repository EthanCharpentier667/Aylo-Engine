---
name: grill-me
description: Question the user, one decision at a time, until a plan or a design has no open choice left, before any code is written. Use when asked to "grill me", "challenge this plan", "poke holes in this", "what am I missing", and on your own when a task holds a design fork that the issue, the docs and the code do not settle.
---

# Grill the user on a plan

The goal is a shared understanding: when it ends, someone who was not there could build the thing from the answers and
make no choice of their own. It is an interview, not a review: you ask, the user decides, nothing is built meanwhile.

## When

- **Asked for** ("grill me", "challenge this"): go through the whole plan.
- **On your own**: only for a real design fork (root `AGENTS.md`, *Autonomy*). A conventional default is not a fork: take
  it, and write it as an assumption in the pull request.

## Before the first question

1. Read what the plan touches: the issue and its epic, the `docs/` page of the module, the `AGENTS.md` files on the
   path, the code itself.
2. List the decisions the plan needs, and which ones depend on which: what a script sees, which side owns the data,
   what breaks for the games that exist, limits, errors, what is left out.
3. Cross out every decision that the code, the docs or the architecture rules already answer. **Never ask what you can
   look up.** If the code contradicts the plan, that contradiction is your first question.

## The interview

- **The decision the others depend on comes first.** Settle a branch before opening the next.
- **One question at a time.** Group only questions that do not depend on each other, four at most, and never in place of
  a follow-up.
- **Every question carries your recommendation**, first, with its reason and what the other choice costs. Use the
  question tool of your harness (`AskUserQuestion` in Claude Code) if it has one, plain text otherwise.
- **Ask with a case, not a concept.** "The boss dies while its arm is held by a joint: what does the script receive?"
  finds more than "how are joints cleaned up?". Show the Luau a game would write when the question is about the API.
- **Follow up.** A vague answer ("the usual way", "we will see") gets a narrower question. An answer that breaks an
  earlier one, or a rule of `AGENTS.md`, is said at once, with both sides.
- **"You choose" is an answer**: take your recommendation, say so, move on.

## Where to push

| Area | Ask what happens when... |
|---|---|
| Script API | a script misspells it, calls it on the wrong side, or already uses the old form |
| Network | the client predicts it, joins late, or receives it before what it refers to |
| Lifecycle | an entity is despawned, disabled or hot reloaded halfway |
| Backends | raylib or the null backend does not support it |
| Scale | there are none, one, or ten thousand |
| Scope | it is left out of this version: what is the smallest useful one? |

## The end

Stop when every branch is settled, or when the user says so. Then:

1. Sum up the decisions, one line each, with what was left out and what stays open, and have the user confirm them.
2. Put them where the work will find them: the issue (`plan-issues`), the `docs/` page of the module, or the pull
   request description. A decision that lives only in the conversation is lost.
3. Start the work only if the user asked for it.
