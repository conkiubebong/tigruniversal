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

No CI configuration exists in the repository yet. Intended rows:

| Host | Steps | Today |
|---|---|---|
| windows-x64 | build, runner `full`, MCP self-tests | runs locally |
| windows-x64 + WSL2 | `record_oracle.ps1`, expect no change in outcomes | runs locally |
| linux-x64, macos, android | none | SKIP |

## Upstream defect: tigr_process timeout

`ProcChild.drain()` reads until both pipes are empty before `pump()` checks the deadline, so a child that writes continuously is not timed out. Measured with `proc_run`, timeout 100 ms, stub printing 400 MB: 320 to 1184 ms elapsed (bounded only because the child stopped). Fix belongs in `tigr_process` (one bounded read per pipe per `pump`). Until then `mcp\mcp_worker.tg` runs its own loop using the private `_drain_one`; `test_mcp` covers it with an endless writer.
