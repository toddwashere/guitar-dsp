# gds-023 self-review

## Lifecycle

The production change starts no new process, file, lock, temporary directory, or watcher. The existing worker thread
still stops through `shutdown_`, notification, and join. The regression fake uses bounded waits and an RAII release
guard declared after the prewarmer, so the gate is released before the prewarmer destructor joins its worker.

Conclusion: no lifecycle leak introduced.

## Concurrency

`enqueue()`, queue removal, in-flight reservation, completion, and cache insertion all use `mu_`. The worker reserves
the key before releasing the mutex for synthesis, so a concurrent enqueue sees the in-flight marker. Completion erases
the marker and caches success or failure under the same lock. Duplicate callers therefore cannot add a second request.

Conclusion: the in-flight race is covered and synchronized.

## Hangs and timeouts

The production path adds no waits. The regression source uses two-second bounded waits for both the synthesis gate and
the start handshake; its RAII guard releases the gate on assertion unwinding.

Conclusion: no unbounded wait introduced.

## Stale state

The in-flight marker is inserted only when a worker removes the current key from the queue and is erased in the same
completion section that populates the cache. Cached success and failure remain the source of truth after completion;
no marker survives a completed request.

Conclusion: no stale bookkeeping remains after synthesis.

## Config source

The change uses only the existing mutex, queue, cache, worker, and condition variable. It does not add configuration,
environment, filesystem, network, or base-ref assumptions.

Conclusion: configuration sources are unchanged and in scope.
