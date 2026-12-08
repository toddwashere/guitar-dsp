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
