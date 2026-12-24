# tigruniversal module map

## Capabilities
| Task | Import | Source |
|---|---|---|
| Load an ELF64 program into a guest process | `tu_load` | `tu_linux.tg` |
| Mounted file system, pipes, processes for the guest | (through `tu_linux`) | `tu_vfs*.tg` |
| Guest threads and futex | (through `tu_linux`) | `tu_linux.tg` |
| Guest threads on several host threads (Windows x64, `dbt`) | `tu_par_run_guest`, `tu_par_workers` | `tu_par.tg`, `windows/tu_threads_windows.tg` |
| Sockets, epoll, select, eventfd (off unless allowed) | `tu_net_allow` | `tu_net.tg`, `tu_sock.tg`, `*/tu_sock_*.tg` |
| Block translator for faster execution | `p.cpu.engine = TU_ENGINE_DBT` | `tu_jit.tg` |
| Guest calls into listed host DLL functions | `tu_ffi_load`, `tu_ffi_run_guest` | `tu_ffi*.tg` |
| Parse and map PE32+ and Mach-O 64 files | `tu_pe_parse`, `tu_macho_parse` | `tu_pe*.tg`, `tu_macho*.tg` |
| Run a simple macOS x86-64 command line program | `tu_darwin_load`, `tu_darwin_run` | `tu_darwin*.tg` |
| Run a loaded process (exit code of the guest) | `tu_run_guest` | `tu_linux.tg` |
| Confine the runtime with the operating system | `tu_sandbox_start`, `TuSandboxSpec` | `tu_sandbox*.tg`, `*/tu_sandbox_*.tg`, `windows/tu_broker.tg` |
| Run a Windows x64 console program ([docs/WINDOWS_GUEST.md](docs/WINDOWS_GUEST.md)) | `tu_win_run` | `tu_win*.tg` |
| Parse ELF64 headers and segments | `tu_elf_parse`, `TuElf` | `tu_elf64.tg` |
| Execute x86-64 instructions (integer, x87, MMX, SSE to SSE4.2, AVX, AVX2, FMA, F16C, BMI1/2) | `tu_step`, `tu_run`, `TuCpu` | `tu_interp.tg` |
| Guest address space with page permissions | `TuMem` | `tu_gmem.tg` |

## Internal files
| File | Role |
|---|---|
| `tu_types.tg` | CPU state, stop codes, permissions |
| `tu_decode.tg` | instruction decoder |
| `tu_fp_*.tg` | FP/SIMD/x87, cpuid, XSAVE/XRSTOR; `tu_fp_host.tg` is the only host-ABI dependent part |
| `tu_sse4.tg`, `tu_avx.tg`, `tu_bmi.tg` | SSE3 to SSE4.2; the VEX encodings (AVX, AVX2, FMA, F16C); BMI1/BMI2 |
| `tu_simd.tg`, `tu_str42.tg`, `tu_soft_v3.tg`, `tu_vec.tg` | vector lane operations, PCMPxSTRx, software FMA/rounding/half floats, vector operand staging |
| `tu_jit_vex.tg` | VEX and bit-count instructions in the block translator |
| `tu_soft*.tg` | the same instructions computed in software (`--features softfp`, for non-x64 hosts) |
| `tu_host.tg`, `tu_host_api.tg`, `tu_gmem_pages.tg` | OS-neutral interface; they select a backend |
| `windows/`, `linux/`, `macos/`, `android/` | the files with OS calls (`android/` binds the `linux/` backends to Bionic) |

## Dependencies
None besides the Tigr compiler built-ins.

## Not supported
Parallel execution of guest threads on Linux and macOS hosts or with the interpreter (they share one host thread), AF_UNIX path sockets, AVX-512, AES, PCLMULQDQ, SHA, GFNI, ARM64 Mach-O programs and Mach-O programs that need more than a few libSystem functions, Windows programs that use threads or DLLs other than `kernel32` and `msvcrt`, Linux ARM64 hosts. Android ARM64 builds but has only run under `qemu-aarch64`, and has no `--sandbox`. The Linux x64 host works only in `--debug` builds. The native macOS ARM64 host needs DaoMai 0.2.39 or later. Linux, macOS and Android hosts have no `dbt`, FFI or MCP server.
