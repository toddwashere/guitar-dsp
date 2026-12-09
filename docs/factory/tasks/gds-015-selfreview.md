# gds-015 self-review

## Lifecycle

The helper starts no persistent process and creates no files or temporary
directories. It changes directory only in its shell process, which exits after
the validator returns. The focused tests clean their temporary directory with
`TemporaryDirectory`.

Conclusion: no lifecycle leak found.

## Concurrency

The helper uses only repository-relative paths and has no mutable shared state.
Two callers can validate the same pinned submodule concurrently. The tests
read metadata and run the validator without changing the checkout.

Conclusion: concurrent gate invocations are safe.

## Hangs and timeouts

The helper invokes the local validator through `bash`; the Fabrica test command
and focused Python tests provide the outer execution timeouts. There are no
network or fetch operations in the helper.

Conclusion: no unbounded operation was added by this card.

## Stale state

The helper resolves its root from its own tracked location, not from the
current working directory, and requires both the submodule directory and its
validator before running. The gitlink is checked at the exact approved SHA by
the focused test.

Conclusion: stale or moving theory data is rejected or detected.

## Config source

The canonical submodule URL remains in `.gitmodules`; the committed gitlink is
the source of the pinned revision. The Test command in `AGENTS.md` invokes the
helper before the existing Release and sanitizer legs. The untracked root
`.fabrica.json` remains untouched as required by the plan and does not include
the new validator command; the committed command is authoritative for delivery.

Conclusion: no machine-specific path or network-dependent config was added.

### Resume pass (after rebase onto main)

- Config source: the pin `3cf4429` is not on GitHub (its `main` is `e6feff1`, the
  initial commit). A new checkout needs a local URL override or a push of
  music-theory-core `main`. The machine-local install command in `.fabrica.json`
  has no override for this submodule. This blocks delivery until Todd decides.
- Stale state: the focused test no longer needs an initialized submodule, as the
  plan requires. The real validator was run in a clean detached worktree: 14 pass.
- Rebase: main added `scripts/ci/benchmark.sh` to the Test row. Both steps are kept.

### Local-only delivery (after the pre-merge finding r0-1)

- Config source: Todd approved local delivery of the pin. `.fabrica.json` now
  overrides the submodule URL with the local repository, and `AGENTS.md`
  documents the same bootstrap. This replaces the "blocks delivery" note above.
- Lifecycle, Concurrency, Hangs, Stale state: documentation only, n/a. The
  documented command was run in a fresh no-recurse clone of the branch.

### After pre-merge finding r1-1

- Stale state: the earlier conclusion was wrong. The helper ran any checked-out
  commit. It now fails unless the submodule HEAD equals the indexed gitlink and
  the submodule has no local changes. The test covers both.
- Concurrency, Lifecycle, Hangs: the new git calls are local and read-only.
- Config source: the pin is read from the index, so a staged pin bump is checked
  against itself before it is committed.
