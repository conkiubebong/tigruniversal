# TigrUniversal
Pure-Tigr cross-OS execution runtime, at an early stage.

Download: `tigruniversal-vX.Y.Z-windows-x64.exe` from the [latest release](https://github.com/conkiubebong/tigruniversal/releases/latest) (unsigned).

Build: `daomai build cli\main.tg -o tigruniversal.exe --path . --release` (DaoMai 0.2.36 or later). Library: `daomai install tigruniversal`. License: MIT or Apache-2.0, at your option ([tigruniversal/](tigruniversal/)).

## Status (2026-12-23, Windows x64 host, DaoMai 0.2.36)
- Works: static and dynamic Linux x64 programs (musl and glibc), BusyBox and its shell, fork/execve/pipes, files through explicit mounts, SSE2 and x87. Interpreter by default; `--engine dbt` translates blocks and is much faster.
- Also: opt-in FFI to listed Windows DLL functions, and `inspect` for PE and Mach-O (those programs do not run).
- Threads and sockets: pthread programs run, but all guest threads share one host thread (no multi-core speedup). TCP and UDP over IPv4/IPv6, epoll, select, eventfd and socketpair; networking is off unless `run --net`.
- Not yet: SSE3/AVX, running Windows or macOS programs, ARM64 and Android hosts.
- Linux x64 host: needs a `--debug` build, and `dbt` does not work there ([tigruniversal/docs/PORTING.md](tigruniversal/docs/PORTING.md)).
- Only the MCP worker is sandboxed ([tigruniversal/docs/SANDBOX.md](tigruniversal/docs/SANDBOX.md)); the command line tool is not. Run trusted programs only.
- Build and test: [tigruniversal/docs/TESTING.md](tigruniversal/docs/TESTING.md). Design: [tigruniversal/docs/INTERFACES.md](tigruniversal/docs/INTERFACES.md).

Start with AGENTS.md, then tigruniversal/docs/ARCHITECTURE.md and tests/MATRIX.md. Implement Windows x64 host / Linux x64 guest first; expand only after conformance gates pass. CLI examples are proposed interfaces.

```
tigruniversal inspect app.elf
tigruniversal run --engine dbt app.elf
tigruniversal check app.elf
tigruniversal test --suite smoke --json
```
