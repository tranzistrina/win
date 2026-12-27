# Cooperative task core (experimental)

Portable C11, caller-owned fixed slot array, no dynamic allocation or runtime dependencies in `src/task.c`. Non-preemptive round-robin dispatch of one bounded cooperative callback at a time; each returns yield, sleep, wait(mask, timeout) or exit. Intended to underpin Win16 task semantics and x86 interpreter slices. It is not a full native context switch, not stackful Win16 scheduling, and does not implement process isolation or an IRQ driver yet.

- Nonzero 32-bit task descriptors with 24-bit generation / 8-bit slot; retire a slot on generation exhaustion instead of reusing stale handles. The host must not reuse handles across scheduler reinitialization.
- Signals accumulate a 32-bit bitmask (coalesced), including before a wait; a wake consumes only matching bits. `TASK_WAIT_FOREVER` disables timeout. `0` timeout polls immediately. Signals do not interrupt timed sleep. Wake reason/bits passed to the task callback on its next run.
- Ticks are caller-provided monotonic relative advances (modulo 2^64, maximum advance/deadline interval < half range). Event arrival takes precedence if observed before a timeout check; at equal simulated timestamp caller ordering determines which event became observable first.
- Callbacks may create or signal tasks but may not recursively call `task_run_one` or advance the clock. Single scheduler-owner execution; not thread-safe. Invalid callback action exits with `TASK_EACTION` rather than silently spinning.
- Exit does not reap automatically; the scheduler owner reaps, obtains result status, and releases external per-task resources. Parent descriptor is metadata only; no automatic child termination. The callback boundary will later be connected to the NE loader and x86 run-budget, the message queue, and app cleanup.

Run `./tests/run.sh` for native strict C11 and ASan/UBSan tests. Bare-metal build use `-ffreestanding -fno-builtin`; an optimizing compiler may lower struct copies to memcpy/memset, which the kernel must provide if needed. No Windows source consulted; independent project module, same MIT and separate NO CLAUDE preference as root project.
