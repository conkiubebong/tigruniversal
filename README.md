# TigrUniversal
Pure-Tigr cross-OS execution runtime, at an early stage.

Download from the [latest release](https://github.com/conkiubebong/tigruniversal/releases/latest) (unsigned, each with a `.sha256`):

| System | Asset | Notes |
|---|---|---|
| Windows x64 | `tigruniversal-vX.Y.Z-windows-x64.exe` | interpreter and `dbt` |
| Linux x64 | `tigruniversal-vX.Y.Z-linux-x64` | `chmod +x`; debug build, interpreter only |
| macOS Intel | `tigruniversal-vX.Y.Z-macos-x64` | `chmod +x`; `xattr -d com.apple.quarantine` after a browser download; interpreter only |
| macOS Apple Silicon | `tigruniversal-vX.Y.Z-macos-arm64` (v0.1.4 and later) | `chmod +x`; `xattr -d com.apple.quarantine` after a browser download; interpreter only |
| Android ARM64 | `tigruniversal-vX.Y.Z-android-arm64` (v0.2.0 and later) | Android 9 or later, command line only (e.g. `adb shell`), `chmod +x`; interpreter only, no `--sandbox`; not tried on a device |

Build: `daomai build cli\main.tg -o tigruniversal.exe --path . --release` (DaoMai 0.2.36 or later; the ARM64 targets need 0.2.39). Library: `daomai install tigruniversal`. License: MIT or Apache-2.0, at your option ([tigruniversal/](tigruniversal/)).

## Status (2026-12-24, DaoMai 0.2.39)
- Works: static and dynamic Linux x64 programs (musl and glibc), BusyBox and its shell, fork/execve/pipes, files through explicit mounts, x87, SSE through SSE4.2, AVX, AVX2, FMA, F16C and BMI1/2 (the x86-64-v3 set; CPUID reports no AVX-512, AES or carry-less multiply). Interpreter by default; `--engine dbt` translates blocks and is much faster (AVX and BMI instructions only when the host CPU has AVX2, FMA and BMI2; otherwise they are interpreted).
- Simple Windows x64 console programs (`run prog.exe`), with a small `kernel32`/`msvcrt` written in Tigr; no threads, no other DLLs ([tigruniversal/docs/WINDOWS_GUEST.md](tigruniversal/docs/WINDOWS_GUEST.md)).
- Also: opt-in FFI to listed Windows DLL functions, `inspect` for PE and Mach-O, and simple macOS x86-64 command line programs: a small stand-in for libSystem, everything else is refused by name ([tigruniversal/docs/DARWIN.md](tigruniversal/docs/DARWIN.md)).
- Threads and sockets: pthread programs run; all guest threads share one host thread unless `run --engine dbt --parallel` (opt-in, Windows x64; [tigruniversal/docs/THREADS.md](tigruniversal/docs/THREADS.md)). TCP and UDP over IPv4/IPv6, epoll, select, eventfd and socketpair; networking is off unless `run --net`.
- Not yet: AVX-512, AES, PCLMULQDQ, SHA, GFNI, ARM64 macOS programs, Linux ARM64 hosts.
- Linux, macOS and Android hosts run the interpreter only, without FFI or the MCP server ([tigruniversal/docs/PORTING.md](tigruniversal/docs/PORTING.md)). What each host passes: [tigruniversal/docs/CROSS_MATRIX.md](tigruniversal/docs/CROSS_MATRIX.md).
- `run --sandbox` confines the runtime itself with the operating system (files outside `--mount`, network without `--net`, new processes, memory); it is off by default. Tested on Windows, Linux and macOS (on macOS there is no memory limit). What it does not protect: [tigruniversal/docs/SANDBOX.md](tigruniversal/docs/SANDBOX.md). It is no VM: do not run deliberately hostile programs.
- Build and test: [tigruniversal/docs/TESTING.md](tigruniversal/docs/TESTING.md). Design: [tigruniversal/docs/INTERFACES.md](tigruniversal/docs/INTERFACES.md).

Start with AGENTS.md, then tigruniversal/docs/ARCHITECTURE.md and tests/MATRIX.md. Implement Windows x64 host / Linux x64 guest first; expand only after conformance gates pass.

```
tigruniversal inspect app.elf
tigruniversal run --engine dbt app.elf
tigruniversal check app.elf
tigruniversal test --suite smoke --json
```
