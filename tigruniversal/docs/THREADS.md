# Parallel guest threads (`run --parallel`)

Opt-in. Windows x64 host, Linux x86-64 guest, `--engine dbt`.

```
tigruniversal run --engine dbt --parallel [--workers N] app.elf
```

`N` is the most host threads used for guest code (default: processors of the process's group minus
one, at most 32). The guest sees that number in `sched_getaffinity`. Without `--parallel` nothing
changes: all guest threads share one host thread.

## What the compiler provides (DaoMai 0.2.38, `docs/ffi.md` of Tigr)

| Primitive | Status |
|---|---|
| `mem.thread_create`, `mem.thread_join` | Windows x64 native only |
| `mem.atomic_load/store/add/cas`, `mem.fence` | Windows x64 native only, 64-bit words only |
| `@callback("C")` + `callback_address` | a thread entry; the function must be in the same module |
| Kernel waits | none built in; `CreateEventW` and friends through `@extern` |
| `mem.map`, `mem.protect` | yes |

Missing:

- **Reference counts are not atomic.** Two threads that only read one object can corrupt it.
  `tests/probes/p32_shared_refcount.tg` (build `--release`): 4 of 5 runs end with `0xC0000374`
  (heap corruption) or `0xC0000005`.
- **Exception state is global**, not per thread. So only one thread may run code that can raise.
- **No thread-local storage, no thread-safe collections, no locks** in the standard library.
- **No atomics narrower or wider than 64 bits** (nothing for guest `lock` on 1, 2, 4 or 16 bytes
  from Tigr code).
- **No threads on Linux or macOS back ends:** `daomai build tests\probes\p33_thread_raw.tg
  --target linux-x64` fails with `call mem.thread_create 2` outside the Linux coverage.

What works, and what the design rests on: a thread that touches only `int` locals and raw memory
is safe beside a program thread that allocates and raises (`tests/probes/p33_thread_raw.tg`).

## Design

- The **program thread** is the only one that runs Tigr code: scheduler, translator, interpreter and
  every system call. Guest processes, descriptors, signals and futexes therefore need no locks.
- **Host threads** (`windows/tu_threads_windows.tg`) run only translated native code, in a loop that
  uses `int` locals and raw memory. Each has its own translator: registers, TLB, jump cache and
  16 MiB code cache. A TLB miss is filled from a plain table without leaving the thread.
- A slice is 2,000,000 instructions, or 50,000 when more guest threads could run than there are
  host threads.
- A system call, or an instruction the translator does not have, ends the slice; the program thread
  performs it.

## Correctness rules (`tu_par.tg`)

- A guest thread's registers and a host thread's translator are touched only while that host thread
  is idle. This includes the upper YMM halves: translated VEX code reads and writes `cpu.xmm` and
  `cpu.ymm_hi` through the pointers in its own context (`J_XMM`, `J_YMM`, set at every dispatch).
- Translated code uses no shared scratch memory. The staging block of the SSE3+/AVX interpreter
  (`tu_vec.vec_mem`) and the FP stubs are global, and only the program thread runs them.
- **Mappings and thread exit:** before any system call outside `x_par_safe` (mmap, munmap,
  mprotect, mremap, madvise, brk, clone, fork, execve, exit, and every call not listed) and before a
  thread is removed, all host threads are stopped. `TuMem.gen` then makes each translator drop its
  TLB and stale code.
- **LOCK:** the translator emits the prefix for the LOCKed instructions it translates; `xchg` locks
  by itself. The others (`cmpxchg8b/16b`, `bt*` on memory) run in the interpreter with all host
  threads stopped.
- **Memory ordering:** guest code runs natively on x86-64, so it keeps x86 ordering; `lfence`,
  `sfence` and `mfence` are translated. Since parallel mode exists only on x86-64 hosts, no weaker
  ordering (ARM64) is involved. An ARM64 translator would need barriers or acquire/release for every
  guest access before it could use this.
- **Futex:** waits and wakes are performed by the one program thread, so the value check and the
  queueing cannot interleave with a wake.
- **Signals:** a host thread's slice is ended when a system call leaves a signal pending for the
  guest thread it runs; signals raised elsewhere are delivered at the end of the slice.

## Limits

- The interpreter engine cannot run in parallel (its state is Tigr objects). Linux and macOS hosts
  cannot either (no threads, no `dbt`). `--parallel` with `--ffi-manifest` is refused.
- System calls are serialized. A program that mostly makes system calls, or that contends on a
  lock, can be slower than without `--parallel`.
- Instructions the translator leaves to the interpreter (x87, `rep` string instructions,
  `cmpxchg16b`, ...) are serialized; with a LOCK prefix they also stop every host thread. Code in
  writable and executable memory (a guest JIT) is interpreted, so it does not speed up.
- Each host thread translates for itself and keeps 16 MiB of code cache.
- The order of threads is no longer reproducible from run to run.
- `--max-insns` counts across all host threads; a guest thread reads its own count with `rdtsc`.
- The tests show absence of failures in the runs made, not a proof of correctness.

## Tests

```
tests\run_parallel.ps1 [-Repeat 20] [-Workers 1] [-Bench]
tests\run_threads_net.ps1 -Engine dbt -Parallel
```

`run_parallel.ps1` runs the guests of `tests/guest/par` natively in WSL and under the runtime and
requires equal output and exit status every time: LOCKed instructions of every kind, store/load
ordering, mmap/munmap/mprotect under running threads, fork with threads, signals and futexes, and
thread and process endings. `avx.c` runs AVX2, FMA and BMI from eight threads and keeps all 16 YMM
registers live across slice ends and signal handlers (skipped without an AVX2 oracle).

## Measured

2026-12-24, 2 x Xeon E5-2686 v4 (the process gets 36 logical processors), `--release`, the machine
about half loaded by other work. `compute.c`: independent parts, no shared writes.

| Guest threads | cooperative, 64 parts | `--parallel`, 64 parts | speedup |
|---|---|---|---|
| 1 | 4.10 s | 4.16 s | 1.0 |
| 2 | 4.21 s | 2.16 s | 1.9 |
| 4 | 4.28 s | 1.14 s | 3.6 |
| 8 | 4.39 s | 0.64 s | 6.5 |
| 16 | 4.28 s | 0.39 s | 10.6 |
| 32 | 4.10 s | 0.32 s | 13 |

With 256 parts (longer run): 16.19 s for one thread, 2.10 s for 8 (7.7x), 1.23 s for 16 (13x),
0.78 s for 32 (21x).

Workloads that share data or make many system calls can be **slower** than cooperative (median of
3): `atomics` 1.49 s against 0.16 s (contention, and `bts`/`cmpxchg16b` stop every thread), `maps`
0.70 s against 0.37 s, `sync` 0.40 s against 0.17 s.

