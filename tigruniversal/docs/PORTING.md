# Porting the runtime to another host

Hosts: **windows-x64** (default), **linux-x64**, **macos-x64** (also runs on Apple Silicon through
Rosetta 2), **macos-arm64** (native) and **android-arm64**. DaoMai cross-compiles all five from
Windows; CI builds and runs all five ([CROSS_MATRIX.md](CROSS_MATRIX.md)). The ARM64 builds need DaoMai 0.2.39 or later. There is no
[Linux ARM64](#linux-arm64) host.

## android-arm64

```powershell
daomai build cli\main.tg -o tigruniversal --path . --release --target android-arm64 --features linux-host,android-host,arm64-host,softfp
```

For Android 9 (API 28) or later. Interpreter only, without FFI or the MCP server, and `--sandbox` is
refused (the Linux sandbox is written for x86-64; [SANDBOX.md](SANDBOX.md)). CI runs it on ARM64
hardware inside a Bionic container (Android 9, API 28); it was not tried on a device or an Android
emulator.

- `linux-host` selects the Linux host layer. `android-host` binds it to Bionic
  (`tigruniversal/android/tu_libc_android.tg`): `libc.so`, `__errno`, `realpath`.
- `statx` and `renameat2` need API 30, so `statx` is filled in from `fstatat`, and a rename that
  must not replace checks for the target first, which is not atomic against other host processes.
- `arm64-host`: `O_DIRECTORY` and `O_NOFOLLOW` have other numbers on AArch64. With the x86-64
  values the host layer follows symbolic links.
- An Android binary's `sys.argv` starts with the program name, unlike a Linux x64 one.
- `softfp` as on macos-arm64 below.

Run on 2026-12-24 with DaoMai 0.2.39, `qemu-aarch64` and the Bionic of Android 14 (API 34) on x86-64
Linux (test oracle only), guest programs as in `tests/run_cross_guests.sh`:

| Suite | Passed | Note |
|---|---|---|
| Unit tests | 16/17 | `test_linux_abi`: 20000 `mmap`/`munmap` took 51 s against a 10 s limit (0.6 s on Windows). `test_sandbox` checks the refusal |
| Fixtures | 24/24 | |
| musl guests | 39/39 | three needed more than the 120 s limit: `net-tcp_threads` 156 s, `fp-libc` 327 s, `fp-x87` 39 min |
| glibc guests | 39/39 | `fp-x87` 40 min |

Emulated software floating point is slow. On the ARM64 CI runner (run 51597151645) all 17 unit
tests and all 39 guests of each libc passed. `fp-x87` is close to 120 s there and exceeded it in a
later run, so CI allows 600 s per program on this host.

## Linux ARM64

Blocked in the compiler: DaoMai 0.2.39 has no such target.

```python
def main() -> None:
    print("hi")


main()
```

```
> daomai build hi.tg -o hi --target linux-arm64
daomai: unsupported target linux-arm64; see daomai target list
```

Its AArch64 generator (`compiler/native/arm64/codegen.tg`) has an internal `"linux"` variant that no
target name selects, and that binds no C library: the heap's `malloc`/`free`, the file functions and
`@extern` calls are emitted only for Bionic and macOS. A glibc target needs those imports from
`libc.so.6` with the interpreter `/lib/ld-linux-aarch64.so.1`. The `android-arm64` binary is not a
substitute: it asks for Android's `/system/bin/linker64`.

On the runtime side the features would be `linux-host,arm64-host,softfp`; that combination is
untested.

## macos-arm64

```powershell
daomai build cli\main.tg -o tigruniversal --path . --release --target macos-arm64 --features macos-host,arm64-host,softfp
```

Older DaoMai releases cannot build it: their ARM64 backend lacks `mem.fill`, most fixed-width
operations and C stack arguments on macOS.

- `softfp`: guest floating-point, SIMD and x87 instructions run in `tu_soft*.tg` instead of host
  stubs. x87 transcendentals are within 1 ulp of hardware, and `rcpps`/`rsqrtps` (and the scalar
  forms) return correctly rounded values where x86 returns an approximation. The feature also builds
  on x64 hosts; `tests/unit/soft_diff.tg` compares it with the host CPU there.
- `arm64-host`: Apple arm64 passes variadic arguments on the stack, so `openat`, `fcntl` and `ioctl`
  are declared with nine fixed parameters; `stat` and `readdir` use the unsuffixed symbols.
- Interpreter only, without FFI or the MCP server.

## macos-x64

```powershell
daomai build cli\main.tg -o tigruniversal --path . --release --target macos-x64 --features macos-host
```

The host layer is `tigruniversal/macos/`, calling `libSystem.B.dylib` directly. The target has no
`mem.map`/`mem.protect` (the compiler stops with `trap: assertion failed`) and no indirect calls:
pages come from `mmap`/`mprotect`, floating-point stubs are entered through `bsearch`, and there is
no JIT, FFI or MCP server. A connect to a bound but not listening port times out on macOS instead of
being refused.

## Build and test (linux-x64)

```powershell
daomai build cli\main.tg -o work\agents\linux\tigruniversal --path . --debug --target linux-x64 --features linux-host
tests\run_linux_host.ps1            # -Suites unit,fixtures,guests,fp
```

`--debug` is required: release builds crash (defect 3). On `loop.elf` the debug build took 3.8 s,
the release build 0.8 s. The binary links `libc.so.6` dynamically.

## What is per host

| Part | Selection (`#if feature("linux-host")`) |
|---|---|
| `tu_host.tg`, `tu_sock.tg`, `tu_gmem_pages.tg` | import the `windows/`, `linux/` or `macos/` backend, same signatures |
| `tu_fp_host.tg` | stub entry (System V: `mov rcx, rdi`) and how a stub is called |
| `cli/main.tg` | Linux `sys.argv` has no program name (Tigr `specs/application-arguments.md`) |
| `tu_sandbox.tg` | `run --sandbox`: a confined child and a broker (Windows), Landlock and seccomp (Linux x64; refused on ARM64), `sandbox_init` (macOS) ([SANDBOX.md](SANDBOX.md)) |

There is no compile-time target predicate in Tigr, only features, so both flags must be given.
The MCP server (`mcp/`) is Windows only. So is the JIT (`tu_jit.tg`): it needs indirect calls
(defect 2), so Linux runs only the interpreter and `tests\run_linux_host.ps1` skips `test_jit*`.
`tu_vfs_nofs.tg` is no longer imported.

Differences of the Linux host layer: files are walked with `openat` + `O_NOFOLLOW` and a symbolic
link below a mount gives `EACCES`. `tu_vfs.tu_host_name` still refuses Windows-specific names
(device names, `:`, trailing dot) on Linux too.

## Compiler defects (DaoMai 0.2.36, `--target linux-x64`)

### 1. `mem.linux_syscall` corrupts live values

```python
import mem


def main() -> None:
    b: int = mem.alloc(8)
    mem.write_u64(b, 0x0A6B6F)
    x: int = len("abc") * 7
    y: int = x + 1
    z: int = x + 2
    q: int = x + 3
    r: int = x + 4
    s: int = x + 5
    t: int = x + 6
    u: int = x + 7
    v: int = x + 8
    n: int = mem.linux_syscall(1, 1, b, 3, 0, 0, 0)
    print(x, y, z, q, r, s, t, u, v, n)


main()
```

Release build prints `128447045685264 1 23 24 ...` instead of `21 22 23 24 ...`. Probable cause, not
checked in the generated code: `syscall` clobbers `rcx`/`r11`. `tu_host_linux` uses libc instead.

### 2. Indirect calls build, then trap

```python
import mem


@extern("C", indirect=True)
def x_call(code: int, scratch: int) -> int:
    pass


def main() -> None:
    p: int = mem.map(4096, 3)
    code: list[int] = [0x48, 0x89, 0xF8, 0xC3]      # mov rax, rdi; ret
    i: int = 0
    while i < len(code):
        mem.write_u8(p + i, code[i])
        i += 1
    mem.protect(p, 4096, 5)
    print(x_call(p, 41))


main()
```

`trap: native DLL calls (@extern) are not supported on Linux`, exit status 0. Direct imports work.
`tu_fp_host` enters its stubs as the comparator of a one-element libc `bsearch`.

### 3. Release code generation crashes the runtime (not yet reduced)

The release build of `cli\main.tg` segfaults where the debug build and Windows do not:

```
tigruniversal run --max-insns 1000 tests/fixtures/spin.elf      # exit 124, correct
tigruniversal run --max-insns 100000 tests/fixtures/spin.elf    # exit 139
```

Most guest programs also die (exit 139 or a trap, exit 70). `--backend=stack` cannot be used with a
build profile, so it was not compared.
