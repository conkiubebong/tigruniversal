# MCP worker sandbox (Windows x64)

Code: `mcp\mcp_sandbox.tg` (setup), `mcp\mcp_worker.tg` (time and output caps). Applies only to workers started by the MCP server. **`tigruniversal run` from the CLI or `tests\run_tests.ps1` is not confined.**

This limits what a compromised runtime can do with ordinary Windows APIs. It is not a VM and has not been independently reviewed. Do not treat it as sufficient for deliberately hostile binaries.

## What is set up for every launch

1. A new AppContainer profile, `TigrUniversal.worker.<server pid>.<time>-<n>`, with no capabilities. Deleted after the run.
2. The package loses write access to its own profile folder (`%LOCALAPPDATA%\Packages\<name>\AC`) and profile registry key.
3. `<run dir>\sandbox-<tag>\in` (read and execute: copies of the runtime and the fixture; the fixture copy's SHA-256 is checked) and `...\out` (modify; the worker's cwd, `TEMP`, `TMP`). The run directory and its reports grant the worker nothing.
4. A job object, attached at process creation: one process, committed memory limit, kill on close, die on unhandled exception, all UI restrictions.
5. Child process creation disabled; only the three standard handles are inherited; no console; environment is `SystemRoot`, `LOCALAPPDATA`, `TEMP`, `TMP`.
6. The process is created suspended, checked (in the job, AppContainer token), then resumed.

## Fail closed

If any step fails, or the firewall service (`MpsSvc`) is not running, or the artifact volume has no ACLs, nothing runs: the case is `FAIL` with `sandbox unavailable: ...` and `isError`. There is no unconfined fallback and no option to turn the sandbox off. `--sandbox-fault identity|profile|network|directory|job|spawn|verify` is a test hook that can only cause refusal.

## What the tests prove

`tests\unit\test_mcp.tg` (`test_sandbox`), with the stub worker attempting each action. Measured 2026-12-23 on Windows 10 19045, NTFS, firewall on: 209 checks passed, 0 failed.

| Attempt | Confined | Same stub unconfined (control) |
|---|---|---|
| Write an absolute path outside | blocked | succeeds |
| Write `in\runtime.exe`, a new file in `in\`, the sandbox dir, the run dir | blocked | no control |
| Write in `out\` | allowed (intended) | no control |
| Read a user file outside | blocked | succeeds |
| Start `cmd.exe` | blocked | succeeds |
| Open the test process for memory write and terminate | blocked | succeeds |
| Create an `HKCU\Software` key | blocked | succeeds |
| Find a global atom (job UI restriction) | blocked | succeeds |
| TCP connect to a loopback listener | blocked, listener sees nothing | succeeds |
| UDP datagram to a loopback receiver | not delivered (`sendto` still reports success) | delivered |
| TCP connect to 192.0.2.1 (no such host) | `WSAEACCES` | no control |
| Write own profile folder or profile registry | blocked | not applicable |
| Job limits and token read from inside | as configured | not limited |
| 1 GiB commit under a smaller limit; wall time; output flood | stopped | no control |
| Each `--sandbox-fault` step | nothing runs (no marker file) | the same case runs without the fault |

## Gaps

- **Reads are not limited to the run directory.** The worker can read whatever grants `ALL APPLICATION PACKAGES` (much of `C:\Windows` and `C:\Program Files`, parts of the registry). Not tested.
- **Writes:** likewise, a file or folder elsewhere on the machine that grants write to `ALL APPLICATION PACKAGES` is writable. None is created by this server; the machine is not scanned for them.
- **Network:** enforced by Windows Filtering Platform rules, not by us. Only the running firewall service is checked; behaviour with firewall profiles switched off, or with third-party firewalls, was not tested. Loopback between processes of the same package is allowed (there is only one process). An administrator can exempt a package from loopback blocking.
- **DNS:** a confined lookup of `example.com` failed (error 11001) on the test machine. The test prints this and does not require it, and name resolution goes through a system service, so do not assume DNS cannot leak.
- **UI restrictions:** only global atoms are tested. Clipboard, desktop, display settings, exit-Windows and handle restrictions are set but unverified.
- **Handle inheritance** is restricted by a handle list; no test tries to use a leaked handle.
- **Kernel attack surface:** no win32k lockdown, no other process mitigation policies, not a Less Privileged AppContainer. A kernel or broker-service vulnerability escapes.
- **Resources:** no disk quota (the worker can fill the volume through `out\` until the time limit), no CPU rate or core limit. `out\` is never pruned.
- **Leftovers:** if the server itself is killed, the job still ends the worker, but the profile (`%LOCALAPPDATA%\Packages\tigruniversal.worker.*`) and the staged copies stay.
- **Runtime layout:** only the runtime executable is staged. A runtime that needs DLLs beside it will not start.
- **The server is not confined.** It parses the manifest and hashes fixtures with the user's full rights; it does not read anything the worker writes to `out\`.
- Windows only; other hosts are `SKIP`.
