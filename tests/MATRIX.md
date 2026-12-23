# Acceptance gates
Run on real hosts, record OS/CPU/compiler commit, fixture hash, exit code, stdout/stderr and timings. Missing hosts are SKIP, never PASS.

| Gate | Cases | Acceptance |
|---|---|---|
| G0 | Tigr FFI, pointers, atomics, TLS, executable memory | Real compiler probes pass |
| G1 | malformed ELF, overflow, static hello, argv, exit | no crash; oracle output matches |
| G2 | arithmetic flags, branches, memory faults, SIMD subsets | interpreter vs native oracle |
| G3 | file, mmap, errno, clocks, pipes, sockets | Linux differential tests |
| G4 | JIT, invalidation, concurrency, signals | interpreter parity |
| G5 | dynamic musl/glibc, BusyBox, shell | documented supported subset |
| G6 | C ABI scalar/struct/buffer/callback | cross-host fixture parity |
| G7 | macOS/ARM64/Android, PE/Mach-O | per-host actual results |
| G8 | fuzz, resource quotas, path escape, malformed MCP | no escape/crash; bounded resources |

Benchmark cold startup, warm execution, CPU loops, syscall throughput, file IO, RSS, p50/p95/p99 against native Linux and WSL2 where available. Same inputs and optimization settings; no dead-code elimination. Run leak soak tests and report live allocations vs RSS. Do not promise speedup before measurements.
