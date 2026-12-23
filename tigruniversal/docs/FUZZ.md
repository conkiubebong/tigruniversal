# Fuzzing (gate G8, robustness)

Deterministic seeded fuzzers in `tests\fuzz\`, written in Tigr. Line numbers refer to the source at the time of the last check (other agents were editing it).

## Run

Build from a snapshot (`work\agents\fuzz\snapshot\`) so concurrent edits do not break the build:

```
daomai build <snap>\tests\fuzz\fuzz_X.tg -o <out.exe> --path <snap> --path <snap>\tests\fuzz --release
```

`fuzz_mcp` also needs `--path E:\github\tigr_json`.

| Fuzzer | Target | Arguments |
|---|---|---|
| `fuzz_elf` | ELF loader, then 40 steps | `--fixtures DIR --seed --start --count --trace` |
| `fuzz_cpu` | random bytes; a faulting instruction must leave registers, flags, rip and memory unchanged | `--seed --start --count --trace` |
| `fuzz_diff` | interpreter/DBT against native Linux (WSL) | `gen --out F.elf --seed --count --list L`; `cmp --native A --tu B --list L` |
| `fuzz_jit` | DBT against interpreter | `run <elf>`; `rand --seed --start --count --budget --trace` |
| `fuzz_syscall` | random syscalls on a long-lived process; TuMem invariants; jail mount at `/m` | `--mnt <dir> --seed --count --trace --episode --start` |
| `fuzz_mcp` | MCP server JSON-RPC input | `gen --out corpus.bin --seed --count`; `check --in responses.txt` |
| `fuzz_quota` | writes the quota repro ELFs | `<outdir>` |
| `fuzz_mem`, `fuzz_leak` | allocation timing; compiler leak repro | none |

Filter output, because guest writes to stderr can be huge (8.5 GB seen once):
`cmd /c "x.exe args <NUL 2>&1 >NUL | findstr /B /C:"FZ" /C:"trap" /C:"fatal""`

Keep `fuzz_jit rand` at 3000 cases per process or fewer (finding 3).

## Findings

### 1. Guest `lseek` traps the runtime (high)
- `tigruniversal\tu_vfs_fd.tg:333`, `tu_seek`: `f.pos = base + offset` overflows. The bound check allows base = offset = 2^62.
- Repro: `fd=open("/",0); lseek(fd,1<<62,SEEK_SET); lseek(fd,1<<62,SEEK_CUR)` (`lseek_overflow.elf`, no mounts needed). Result: `trap: integer overflow in '+'`, exit 70.
- Fix: before adding, `if offset > 0 and base > 9223372036854775807 - offset: return -TU_EINVAL`.

### 2. Failed allocation for guest memory traps instead of returning ENOMEM (high)
- `tigruniversal\tu_gmem.tg:131` (map), also `:170` (carve) and `:287` (duplicate). `mem.alloc` traps.
- Repro: `mmap_big.elf` (520 MB mmap) under MCP with `--memory-mb 256`: `trap: mem.alloc: out of memory`, exit 70. At 512 MB it passed.
- Fix: allocate through the host layer (VirtualAlloc may return 0), have `map` return False, and return ENOMEM.

### 3. Guest-driven memory leak (high)
- **Fixed (worked around); the compiler defect is still open.** `x_sync` clears `x_slots` in place, and the decode cache state is now fields of `TuCodeCache`. Test: `tests\unit\test_jit_leak.tg` (both engines; grew 128 MiB per 2000 flushes before, under 16 now).
- Minimal compiler repro: reassigning any global list or object leaks the old value (fields, locals and element stores are freed):
```
g: list[int] = []

def reset() -> None:
    global g
    g = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]

# 300,000 calls of reset(): 58 MiB peak commit
```
- `tigruniversal\tu_interp.tg:1219`, `x_sync`: `x_slots = x_empty_slots()` (8192 entries) after a code mapping change or `madvise`. Interpreter and DBT both.
- Repro: `madvise_loop.elf`, about 65-76 KB per call. Peak memory: 37 MB at `--max-insns 6000`, 234 MB at 24000, 1050 MB at 96000.
- Root cause is a Tigr compiler defect: reassigning a global list never frees the old one. Minimal repro `tests\fuzz\fuzz_leak.tg`: +63 MiB per 1000 global reassignments, flat for locals.
- Fix: in the compiler (upstream), per AGENTS.md.

### 4. DBT executes past the instruction budget (medium)
- **Fixed** as suggested. Test: "limit at interpreter exit" in `tests\unit\test_jit.tg`.
- `tigruniversal\tu_interp.tg:1325`: the `J_MISS`/`J_STEP` path runs one more instruction even when `done >= max_insns`.
- Repro: bytes `97 e3 f0` (xchg eax,edi; jrcxz), budget 1, DBT executes 2 (`fuzz_jit rand --start 367 --count 1`).
- Fix: `if (reason == J_MISS or reason == J_STEP) and done < max_insns:`.
- Checked on the snapshot: with this line patched, DBT/interpreter differences went from 37 in 3000 to 0 in 30,000.

### 5. `--max-insns` does not bound CPU time: REP (medium)
- **Fixed**: at most `X_REP_CHUNK` (4096) elements per step; a longer REP keeps rip on itself and each chunk counts as one instruction. Tests: "rep chunk", "rep bulk chunk" and the two resume checks in `tests\unit\test_jit.tg`.
- `tigruniversal\tu_interp.tg:627`, `x_string`: a whole REP counts as one instruction. Forward movs/stos have a bulk path (`x_bulk`), but lods, cmps, scas and DF=1 run element by element.
- Repro: `rep_lods.elf --max-insns 14` takes 16 s (one `rep lodsb`, 256 MiB).
- Fix: run a bounded chunk per step, resume at the same rip, and count each chunk.

### 6. `--max-insns` does not bound CPU time: region splitting (medium)
- `tigruniversal\tu_gmem.tg:137`, `carve`: every split copies the remaining region.
- Repro: `carve_loop.elf` (mprotect every second page of 256 MiB) with `--max-insns 400`, about 65 mprotects: 25 s on the last build.
- Fix: split without copying (shared host block plus offset), or charge copied bytes to the budget.

### Minor
- 16-bit `shld`/`shrd` with count > 16 reports unsupported; hardware executes it.
- The MCP memory limit is applied after process start (already in `TESTING.md`).
- Guest sleep and poll timeouts are not bounded by `--max-insns`.

## Coverage

| Area | Cases | Result |
|---|---|---|
| ELF loader | about 430k, seeds 1-4 and 9 | no crash or invariant violation |
| CPU random bytes | about 16M, seeds 1-4 and 9 (includes FP stubs with random FPU/MXCSR state) | no crash or state violation |
| Differential vs WSL, interpreter | 172k (seeds 1-3, 10-49) plus 32k (seeds 60-67) | 0 differences |
| Differential vs WSL, DBT | 40k (seeds 1-3, 10-16) plus 32k (seeds 60-67) | 0 differences |
| Memory/signal/time syscalls | 600k, seeds 2-7 (older snapshot) | no trap |
| File syscalls with rw mount | seeds 1-6 and 9-10, 20k-40k each | no trap, no escape from the jail |
| MCP JSON-RPC | 4000 lines per seed (1-5, 7, 8) plus 16 edge cases | all replies valid, no crash or hang, no bug found |

The differential cases are non-faulting instructions only; fault behaviour is not compared with native.

## Not covered

- Newly added syscalls have no systematic fuzzing, only rare random numbers: poll, ppoll, clone/fork/vfork, execve, wait4/waitid, rt_sigsuspend, rlimit, sysinfo, affinity, ids, chmod and similar.
- PE and Mach-O loaders, FFI.
- Disk use from many files on rw mounts was not measured.
- Harness limitation: `fuzz_syscall` can draw `poll` with a long timeout and sleep (seed 11, case 8309). This is Linux behaviour, not a runtime bug; skip numbers 7, 23, 232, 270 and 271 in `run_one` for long runs.
