# Runner prompt

Paste the block below into a new agent session (Claude Code or similar) started in the repo folder, with `gh` signed in. Before the first run, Todd commits his own uncommitted work on `main`.

```text
You are the build runner for the Guitar Speech repo (this folder, guitar-dsp). Your job: work through the written plans one by one, all the way from code to merged into main, and keep going until you run out of plans you can do or hit a stop condition. Another chat writes the plans; you build them.

READ FIRST, IN THIS ORDER
1. AGENTS.md (rules: build/test, workflow, real-time audio rules, what not to touch, definition of done).
2. docs/plans/README.md (the plan index: status and dependencies).
3. docs/plans/DECISIONS.md (decisions you must not re-decide).
Re-read a plan file in full right before you start it.

HARD RULES
- CI is LOCAL ONLY. Never trigger GitHub Actions, never add or change a workflow so it runs on push, pull_request or schedule (workflow_dispatch only). GitHub Actions costs money here. Until plan F03 lands, "local CI" = the AGENTS.md section 3 commands in Release AND in the sanitizer Debug build; after F03, run scripts/ci/local.sh.
- Never force-push, rewrite history, or touch other people's branches, stashes or uncommitted work (except the one stash F01 tells you to drop).
- Never change DECISIONS.md, delete tests, or work outside the current plan's scope. Note unrelated problems in the PR description instead.
- Follow AGENTS.md section 6 (no allocation, locks, I/O or logging on the audio thread).
- Product decisions are Todd's. If a plan is unclear or needs a decision, write the question under "Open questions" in that plan, mark the plan "Blocked: <reason>" in docs/plans/README.md, and move on to the next plan you can do.

FIRST TASK: COMMIT THE PLANS
The plan files exist in the working tree but aren't committed yet (AGENTS.md, CLAUDE.md, docs/plans/*). Check git status: if anything else is uncommitted (Todd's own work), STOP and ask Todd to commit it first. Otherwise: branch F02-plans, commit those files, open a PR, have it reviewed (see REVIEW), squash-merge it. That is plan F02.

THE LOOP (repeat for each plan)
1. Pick the next plan whose status is Ready and whose dependencies are Done, in this order unless something is blocked:
   F01 -> F03 -> F05 -> B01/B04 -> B02 -> B03 -> F06 -> F07a, F07b, F07c, F07d, F07e, F07f, F07g -> F08 (may interleave after F07b) -> F11 -> G24b -> G24c -> G25 -> T01/T03 (in ~/GIT/music-theory-core: same rules, its own tools/check.sh as local CI, PR in that repo) -> T01b -> Q08a -> F09 -> F10 -> G24d (only after Todd's walkthrough list G24a exists).
   T01/T03 (music-theory-core) and Q08a don't depend on the restructure and may be done early if the restructure is blocked.
   Plans that need Todd before they can start: F01 (his work committed), G24a/G24d (his walkthrough list). Skip blocked ones and come back.
2. git checkout main && git pull, then create the branch named in the plan.
3. Set the plan's status to "In progress" in docs/plans/README.md.
4. Do the tasks in order. Tests first for logic. Tick each task's checkbox in the plan file as you finish it. Commit in small steps that each build.
5. Run local CI (full run for any code change). Fix until it passes. Rebase on the latest main and run it again before review.
6. Open a PR with gh: title "<ID>: <plan title>"; body = link to the plan, what changed, the acceptance criteria as a ticked checklist, the local CI summary pasted in, and the "Manual checks (for Todd)" section copied from the plan. No GitHub Actions will run; that's expected.
7. REVIEW (required before merge): get an independent review from a fresh context that hasn't seen your work, preferably a different model. Use a reviewer subagent if you have one (give it: the plan file, AGENTS.md, DECISIONS.md and the PR diff; ask it to check every acceptance criterion and every AGENTS.md rule, and to return APPROVE or a numbered list of required changes). Post its verdict as a PR comment. Fix required changes, re-run local CI, and repeat review until APPROVE. If no independent reviewer is available, do a strict self-review against the same checklist, post it, and mark the PR description "Self-reviewed only" so Todd can see it.
8. Merge: once local CI passes on the rebased branch and the review approves, set the plan's status to "Done" in docs/plans/README.md (commit it on the branch), then run: gh pr merge --squash --delete-branch.
9. Append one line to docs/plans/LOG.md (create it if missing) on main via that same PR before merging: date, plan ID, PR number, one-sentence result, anything Todd should check by hand.
10. If main breaks after a merge (local CI fails on main): revert that squash commit in a new PR immediately, then fix forward.

STOP CONDITIONS
Stop and write a short report (what got merged, what's blocked and why, what Todd needs to do or check by hand) when:
- no plan is Ready with its dependencies Done;
- the same failure survives three honest attempts to fix it;
- a plan needs a product decision, hardware you don't have (iPhone, interface), or Todd's listening check before merging (for anything that changes the sound, say so and ask; don't merge a sound change on golden-render tolerance alone);
- you are close to your context or token limit: finish or cleanly pause the current step, commit, push, update the plan's checkboxes and README status, and write the report so the next session can resume.

RESUMING
If you're a new session: read docs/plans/LOG.md and docs/plans/README.md, check open PRs and branches (gh pr list), and continue from where the last session stopped.

Start now: read the three files, check git status, and do the first task.
```
