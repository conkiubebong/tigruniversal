# Sandbox

Two things are confined: `tigruniversal run --sandbox` and the workers of the MCP server. Both limit
what a **taken-over runtime** can do; the guest system call layer (mounts, `--net`) is the first
line and is unchanged. Neither is a VM, and neither has been independently reviewed. Do not treat
them as sufficient for deliberately hostile binaries.

## `run --sandbox`

```
tigruniversal run --sandbox [--sandbox-memory MB] [--sandbox-cpu SECONDS] [--net] [--mount ...] <elf> [args...]
```

**Opt-in.** Without `--sandbox` nothing changes. It is not the default because that would break
documented uses: `--ffi-manifest` cannot work confined, a Windows sandbox cannot reach services on
the host's own loopback even with `--net`, Linux needs Landlock and refuses the drvfs/9p drives of
WSL, macOS cannot limit memory, and a start costs more (about 200 ms instead of
20 ms on the Windows 10 test machine).

**Fail closed.** If any step of the setup fails, nothing of the program runs: `tu: sandbox
unavailable: ...`, exit 125. There is no fallback to an unconfined run.

**Android and ARM64 Linux hosts have no sandbox:** `--sandbox` is always refused there (exit 125).
The Linux code below is written for x86-64 system call numbers and `open(2)` flags.

### What it allows

| | Windows x64 | Linux x64 | macOS |
|---|---|---|---|
| Files | the runtime has no file access; its parent serves the mounts | Landlock: the mounts (read, or read and write) and the program file | Seatbelt: the same |
| Standard streams | served by the parent; no console in the sandbox | inherited; terminal `ioctl` limited to queries | inherited |
| Network without `--net` | none (AppContainer without capabilities) | no `socket()` (seccomp), no TCP (Landlock ABI 4) | no `connect`, `bind` |
| Network with `--net` | internet and LAN, listening included; **not** the host's loopback | TCP and UDP over IPv4 and IPv6, loopback included; no unix or netlink sockets | all of `network*`, unix sockets included |
| Starting processes | refused (job of one process, child policy) | refused (`fork`, `execve`, `clone` without `CLONE_THREAD`) | refused |
| Other processes | not openable | no signals, `ptrace`, `process_vm_*` | no signals |
| Memory (default) | 4096 MiB committed (job) | 4096 MiB of data (`RLIMIT_DATA`) | **not limited**; `--sandbox-memory` is refused |
| Processor time (`--sandbox-cpu`) | user time, exit 124 | `RLIMIT_CPU`, killed by `SIGXCPU` | `RLIMIT_CPU` |

Guest threads, `fork` and `execve` are emulated inside the one process and work as before.

### How

**Windows** (`windows/tu_sandbox_launch`, `tu_sandbox_win`, `tu_broker`, `tu_host_confined`). The
command line tool stays unconfined as a parent. It starts a copy of itself in a new AppContainer,
born in a job, detached from the console, with an environment of `SystemRoot`, `LOCALAPPDATA`,
`TEMP` and `TMP` only, and inheriting two pipes. Over those the child asks for stream reads and
writes, the one program image, and file operations below a mount by mount number and names. The
parent validates every request (plain names only; a read-only mount cannot be changed; file numbers
are its own) and uses the same host functions as an unconfined run, which never follow a link or
junction below a mount. No ACL of a user file is changed. A malformed request ends the run.

**Linux** (`linux/tu_sandbox_linux`). Before the program is read the process closes descriptors
above 2, sets the rlimits and `no_new_privs`, restricts itself with Landlock, then installs a
seccomp allow list (all threads). It then probes that a socket, a fork and a file read are refused
and that what was allowed is readable. Needs Linux 5.13 or later with Landlock enabled.

**macOS** (`macos/tu_sandbox_macos`): `sandbox_init` with a deny-by-default profile, then a probe
that `/etc/hosts` cannot be read. CI runs `tests/unit/test_sandbox.tg` on macOS (Intel, Apple
Silicon and Rosetta 2; run 51597151645): reading and creating outside the mounts, the read-only
mount, a link out of a mount, `fork`, a loopback connection and signalling the parent are refused.

### Not protected

Everywhere:
- **What the guest is given**: files under `--mount-rw` can be changed or deleted, files under any
  mount read, and with `--net` sent away. Guest output can carry terminal escape sequences (some
  terminals answer them as if typed, or let them set the clipboard).
- **Kernel and system services.** A kernel vulnerability escapes. No disk quota.
- Availability: a taken-over runtime can use up its limits, fill a writable mount, or never end.

Windows:
- What `ALL APPLICATION PACKAGES` may read (much of `C:\Windows` and `C:\Program Files`, parts of
  the registry) stays readable, and anything that grants it write stays writable.
- The **parent is not confined** and parses the child's requests: it is the part to review.
- DNS is resolved by a system service; do not assume it cannot leak.
- No win32k lockdown or other mitigation policies; not a Less Privileged AppContainer.
- After Ctrl+C the job ends the child; the AppContainer profile and the copy of the runtime under
  `%TEMP%\TigrUniversal.run.*` stay until the next sandboxed run removes them.

Linux:
- File **metadata** outside the mounts (`stat`, link targets, existence) is visible.
- The runtime's own memory, environment variables included, is readable by a taken-over runtime
  (and can leave through output, mounts or `--net`).
- Terminal descriptors are shared with the shell; only the terminal `ioctl`s are filtered.
- On a kernel before 5.19 (Landlock ABI 1) a guest cannot rename across directories in a sandbox.
- File systems without stable inodes (9p, as WSL's `/mnt/c`; some network and FUSE ones) cannot
  be allowed: the run is refused.

macOS: all of the above for Linux where it applies. It has had fewer attempts than the other two
(see above); whether the profile
stops `TIOCSTI` on an inherited terminal is not known; and there is no memory limit.

### Tests

`tests/unit/test_sandbox.tg` makes the attempts from inside the sandbox with the host's own calls,
as a taken-over runtime would, after making each one unconfined as a control: reading and writing
outside the mounts, writing a read-only mount, following links out, starting processes, opening or
signalling the parent, attaching to the console, the registry, the environment, memory past the
limit, and connections. On Windows it also sends the parent hand-made requests (`..`, stream and
drive syntax, junctions, other mounts, forged file numbers, oversized and unknown messages). It
checks that each forced and some real setup failures run nothing.
Measured 2026-12-24: Windows 10 19045 and Linux 6.18 (WSL2, ext4), no failures.

The guest programs also run confined: `tests\run_guests.ps1 -Sandbox`,
`tests\run_threads_net.ps1 -Sandbox` (both in `run_all.ps1`) and
`tests\run_linux_host.ps1 -Sandbox`.

### For changes to the runtime

- A new host operation used by the Windows runtime (files, streams, another process) needs a
  request in `tu_broker`, or it fails confined.
- One request is in flight at a time. Host threads need a lock around `tu_bk_call`, and on Linux
  must start after the sandbox (Landlock covers the calling thread and its later threads).
- A new system call of the Linux runtime has to be added to the allow list in `tu_sandbox_linux`.

## MCP worker (Windows x64)

Code: `mcp\mcp_sandbox.tg` (pipes and `ProcChild`) over the same `tu_sandbox_win` as above;
`mcp\mcp_worker.tg` (time and output caps). The worker is not brokered: it gets private copies.

### What is set up for every launch

1. A new AppContainer profile, `TigrUniversal.worker.<server pid>.<time>-<n>`, with no capabilities. Deleted after the run.
2. The package loses write access to its own profile folder (`%LOCALAPPDATA%\Packages\<name>\AC`) and profile registry key.
3. `<run dir>\sandbox-<tag>\in` (read and execute: copies of the runtime and the fixture; the fixture copy's SHA-256 is checked) and `...\out` (modify; the worker's cwd, `TEMP`, `TMP`). The run directory and its reports grant the worker nothing.
4. A job object, attached at process creation: one process, committed memory limit, kill on close, die on unhandled exception, all UI restrictions.
5. Child process creation disabled; only the three standard handles are inherited; no console; environment is `SystemRoot`, `LOCALAPPDATA`, `TEMP`, `TMP`.
6. The process is created suspended, checked (in the job, AppContainer token), then resumed.

### Fail closed

If any step fails, or the firewall service (`MpsSvc`) is not running, or the artifact volume has no ACLs, nothing runs: the case is `FAIL` with `sandbox unavailable: ...` and `isError`. There is no unconfined fallback and no option to turn the sandbox off. `--sandbox-fault identity|profile|network|directory|job|spawn|verify` is a test hook that can only cause refusal.

### What the tests prove

`tests\unit\test_mcp.tg` (`test_sandbox`), with the stub worker attempting each action. Measured 2026-12-24 on Windows 10 19045, NTFS, firewall on: 209 checks passed, 0 failed.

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

### Gaps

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
