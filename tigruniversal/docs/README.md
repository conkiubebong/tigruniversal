# tigruniversal

## Contents
- [Library use](#library-use)
- [Command line](#command-line)
- [Limits](#limits)
- [Design documents](#design-documents)

## Library use
`tu_load` takes the ELF image in a `mem` buffer, plus `argv` and `envp`. A non-empty `p.error` means it did not load.

```python
import fs
import mem

from tigruniversal import TuProc, tu_load, tu_run_guest

data: list[int] = fs.read_bytes("app.elf")
buf: int = mem.alloc(len(data))
i: int = 0
while i < len(data):
    mem.write_u8(buf + i, data[i])
    i += 1
argv: list[str] = ["app"]
env: list[str] = []
p: TuProc = tu_load(buf, len(data), argv, env)
mem.free(buf)
if p.error != "":
    print(p.error)
else:
    print(tu_run_guest(p, 1000000000))
    p.m.release()
```

Build natively (`daomai build app.tg -o app.exe`); the runtime uses FFI, which `daomai run` does not support.
Check that the file exists before `fs.read_bytes`: a missing file traps.

## Command line
```
daomai build cli\main.tg -o tigruniversal.exe --path . --release
tigruniversal run [--engine dbt] [--parallel] [--workers N] [--mount GUEST=HOST] [--mount-rw GUEST=HOST] [--net] app.elf [args...]
tigruniversal inspect file [--json]
```
Dynamic programs need their loader and libraries inside a mounted tree. No host file is visible unless mounted.
`--ffi-manifest PATH` allows calls to the listed Windows DLL functions; those run unconfined.

## Limits
- Not a security sandbox: run trusted programs only.
- Guest threads take turns on one host thread, so no multi-core speedup, unless `--parallel` (opt-in; Windows x64 and `--engine dbt` only, see [THREADS.md](THREADS.md)).
- `--net` gives the guest the whole network of the host, not only loopback. Without it `socket()` fails.
- No AF_UNIX path sockets, netlink, raw sockets or PI futexes; `clone3` is not implemented.
- The default interpreter is slow for CPU-heavy programs; `--engine dbt` is faster (Windows only).

## Design documents
| File | Subject |
|---|---|
| [ARCHITECTURE.md](ARCHITECTURE.md) | Layers and planned modules |
| [INTERFACES.md](INTERFACES.md) | Decisions and interfaces between parts |
| [LAYOUT.md](LAYOUT.md) | Repository tree |
| [CAPABILITIES.md](CAPABILITIES.md) | Measured compiler capabilities and defects |
| [REUSE.md](REUSE.md) | Existing Tigr code that can be reused |
| [REFERENCES.md](REFERENCES.md) | Reference repositories and licenses |
| [TESTING.md](TESTING.md) | Build and test commands |
| [PORTING.md](PORTING.md) | Linux host |
| [SANDBOX.md](SANDBOX.md) | MCP worker sandbox and its gaps |
| [THREADS_NET.md](THREADS_NET.md) | Guest threads and sockets |
| [THREADS.md](THREADS.md) | Guest threads on several host threads |
| [FFI.md](FFI.md) | Guest to host calls |
| [FORMATS.md](FORMATS.md) | PE and Mach-O loaders |
| [DARWIN.md](DARWIN.md) | macOS x86-64 guests |
| [FUZZ.md](FUZZ.md) | Fuzzing and findings |
