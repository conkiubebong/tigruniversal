# Testing

All commands run from the project root. `daomai` is `%LOCALAPPDATA%\Programs\Tigr\SelfHost\daomai.exe`.

## Build

```powershell
daomai build cli\main.tg -o work\bin\tigruniversal.exe --path . --release
tests\run_all.ps1        # clean build and every suite (WSL Debian + work\musl for the differential ones)

$paths = tests\mcp_modules.ps1   # fetches the pinned modules into work\mcp-modules
daomai build mcp\universal_mcp.tg -o work\bin\tigruniversal-mcp.exe @paths --release
daomai build tests\unit\test_mcp_stubworker.tg -o work\bin\test_mcp_stubworker.exe @paths --release
daomai build tests\unit\test_mcp.tg -o work\bin\test_mcp.exe @paths --release
```

The MCP server's modules (tigruniversal/docs/REUSE.md) are pinned by commit in `mcp/modules.lock.json`. To update
one, change its commit there; the `mcp` job of `matrix.yml` builds and tests the result.

`tests\unit\test_sandbox.tg` (escape attempts) is one of the unit tests. `run_guests.ps1`, `run_threads_net.ps1` and
`run_linux_host.ps1` take `-Sandbox` to run their guests with `--sandbox` ([SANDBOX.md](SANDBOX.md)).

## Fixtures

```powershell
tests\fixtures\record_oracle.ps1     # regenerate, verify natively in WSL2 Debian, write manifest.json
```

`gen_fixtures.tg` hand-assembles the ELF files and writes `specs.json`. `manifest.json` is the allowlist used by the runner and the MCP server.

| Category | Cases | Expectation comes from |
|---|---|---|
| valid | hello, argv, exit42, loop | native Linux |
| fault | read page 0, write to text, div by zero, ud2 | native Linux (exit 128+signal) |
| limit | spin (`--max-insns`), spam (2 MiB output) | native Linux (spin: `timeout` gives 124) |
| policy | net_socket | mcp/SPEC.md: Linux allows `socket()`, the runtime must not |
| malformed | 13 broken headers | tigruniversal/docs/INTERFACES.md: exit 125. Native results are recorded but are not the expectation |

WSL is an oracle only. Without it `record_oracle.ps1` exits 3 and leaves `manifest.json` alone.

## x86-64-v2/v3 differential tests

```powershell
tests\simd\run.ps1 [-Engine interp|dbt] [-Exe path] [-Only name]
tests\simd\run.ps1 -Exe work\bin\tu_softfp.exe -SoftFp      # a --features softfp build
```

Each guest in `tests/simd` is built in WSL2 Debian, run natively and under the runtime, and the two outputs must be identical. The host CPU needs AVX2, FMA and BMI2 (otherwise SKIP, exit 3); `libc` also needs gcc with static glibc.

| Guest | Covers |
|---|---|
| `sse4` (legacy and VEX builds) | SSE3, SSSE3, SSE4.1, SSE4.2 (PCMPxSTRx with every imm8), POPCNT, CRC32, FISTTP |
| `avx` | AVX and AVX2, the 32 compare predicates, gathers, masked loads/stores and their faults |
| `fma` | every FMA form and F16C, with rounding modes, DAZ, FTZ and MXCSR flags |
| `bmi` | BMI1, BMI2, LZCNT, TZCNT, POPCNT, MOVBE with flags |
| `state` | CPUID, XGETBV, XSAVE/XRSTOR, YMM state across fork, threads and signals, a gather resumed after a fault |
| `vexmap` | every VEX encoding of maps 1-3 and the legacy 0F 38 / 0F 3A / SSE3 opcodes: which fault and what the others compute (not AES, PCLMULQDQ and other unreported extensions) |
| `libc` | a static glibc program built with `-O3 -march=x86-64-v3` |

Differences by design: an unsupported instruction raises SIGILL only when the guest has a handler (otherwise a diagnostic and exit 132); a `softfp` build rounds RCPPS/RSQRTPS correctly instead of approximating; the fault address reported for a masked store varies between CPUs and is not compared.

## Runner

```powershell
tests\run_tests.ps1 [-Suite smoke|malformed|full] [-Exe path] [-OutDir work\test-results]
```

Writes `results.json` and `junit.xml`. Exit 0 = PASS, 1 = FAIL, 3 = SKIP (no runtime). `smoke` = valid + fault. `tigruniversal test` is not implemented in the CLI; use this script.

## MCP server

```
tigruniversal-mcp --stdio [--fixture-root tests\fixtures] [--runtime path] [--artifact-root work\mcp-runs]
                  [--timeout-ms 10000] [--memory-mb 512] [--max-output 65536]
```

The runtime defaults to `tigruniversal.exe` next to the server. Each run writes stdout, stderr, `junit.xml` and `report.json` under `<artifact-root>\<run_id>`; nothing prunes that folder.

Self-tests (start the real server; a stub runtime covers timeout, flood, memory and environment cases, then the real runtime and fixtures are used):

```powershell
work\bin\test_mcp.exe work\bin\tigruniversal-mcp.exe work\bin\test_mcp_stubworker.exe
```

Limits of the server:
- The worker runs in an AppContainer with no capabilities, with job limits set at process creation; nothing runs if that setup fails. Remaining gaps are listed in [SANDBOX.md](SANDBOX.md). The command line tool is confined only with `run --sandbox`.
- Requests run one at a time; there is no cancellation.
- Only windows-x64 exists; other host profiles return SKIP.
- `universal_compare` uses the recorded oracle result; it does not start WSL.
- `spam` always FAILs through MCP with the default output cap (2 MiB > 64 KiB), so the `full` suite is FAIL there while `run_tests.ps1` can pass it.

## CI matrix

`.github/workflows/matrix.yml` runs on every push to `main`; results are in [CROSS_MATRIX.md](CROSS_MATRIX.md).

| Job | What it runs |
|---|---|
| `test (<host>)`, six of them | unit tests, fixtures and static C guests against native Linux output |
| `mcp` (windows-x64) | builds the MCP server from the pinned modules and runs its self-tests |
| `windows-oracle`, `guests-windows` | Windows and macOS guests, `tests/simd` and `tests/run_parallel.ps1` on Windows. The first job builds the C programs on Linux and records their native output (`tests/ci_oracle.sh`); the runners read it with `-Prebuilt` |

Runners are a mix of Intel and AMD. When either side of a `-Prebuilt` comparison is not Intel,
`tests/simd/run.ps1` leaves out DPPS, RCP/RSQRT, a gather that faults half way and all of `vexmap`,
so run the suite locally on an Intel CPU after changing SIMD code. Not in CI: dynamic guests,
BusyBox, FFI, the threads and network runners and the sandboxed guest runs (`tests/run_all.ps1`).
## Upstream defect: tigr_process timeout

`ProcChild.drain()` reads until both pipes are empty before `pump()` checks the deadline, so a child that writes continuously is not timed out. Measured with `proc_run`, timeout 100 ms, stub printing 400 MB: 320 to 1184 ms elapsed (bounded only because the child stopped). Fix belongs in `tigr_process` (one bounded read per pipe per `pump`). Until then `mcp\mcp_worker.tg` runs its own loop using the private `_drain_one`; `test_mcp` covers it with an endless writer.
