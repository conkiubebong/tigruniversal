# Architecture
Host CLI/SDK -> binary loader -> guest process -> CPU engine -> guest ABI -> virtual kernel -> host backend.

## Modules
TigrBinary (bounded parsing), TigrELF, TigrPE, TigrMachO (format loaders), TigrABI (calling conventions), TigrDBT (decoder/lifter), TigrJIT (machine code), TigrKernel (guest handles/processes), TigrVFS (mounts/path semantics), TigrLinuxABI, TigrWindowsABI, TigrDarwinABI, TigrAndroidABI, TigrFFI, TigrSandbox. Keep platform-independent interfaces separate from OS FFI. Reuse existing modules where verified.

## Execution
Start with interpreter as correctness oracle. Map guest virtual addresses independently from host pointers. Decode bounded basic blocks; lift explicit flags, register widths, memory order and faults into typed IR. JIT only verified blocks; enforce W^X, invalidate cache on guest code writes, handle indirect branches and syscall instructions through controlled dispatch. Never execute unvalidated guest code directly. Same-ISA fast paths require proof of confinement. Apple Silicon requires supported JIT permissions and cache synchronization. Preserve precise exceptions and guest thread state. Cross-ISA support follows same-ISA correctness.

## ELF/Linux
Validate headers, segments, overflow, alignment, permissions. Build stack argc/argv/envp/auxv; static ELF first, then PT_INTERP, relocations, TLS, guest dynamic linker. Implement syscall numbers per architecture; translate errno, flags and structures. Guest FD table, cwd, virtual PID, clock, signals, mmap, futex, sockets, epoll. Windows IOCP and macOS kqueue require semantic adapters, not direct substitution. fork/exec, shared mappings and process lifecycle are separate milestones. Unsupported calls return ENOSYS and diagnostics. Linux rootfs per instance; no host root access by default.

## Cross-platform libraries
Explicit typed C ABI signatures; SysV x64 vs Win64 vs AAPCS64, aggregate return, stack alignment, callback trampolines, TLS. Copy buffers across isolated address spaces by default; opaque handles for guest allocations; free in owning runtime. Reject unknown signatures, unsupported varargs and C++ ABI. Default out-of-process worker for untrusted binaries; in-process only trusted workloads with explicit opt-in.

## Platform expansion
Windows x64/Linux x64 guest first; macOS Intel and Apple Silicon, Linux host, Android ARM64 next. PE requires imports, SEH, Win32/NT behavior; Mach-O requires dyld, Mach APIs and framework compatibility. Android APK/ART/framework and proprietary macOS GUI frameworks are out of initial scope. No claim of universal compatibility. No guest kernel or full VM in initial design.

## Security
Treat binaries as hostile input. Bound parsing and allocations; default deny network and host filesystem, explicit read-only mounts; enforce time/memory/process quotas in worker. Never expose raw host syscall dispatch. Use OS sandbox primitives where available; document gaps and fail closed for untrusted execution. Audit all FFI and JIT memory paths.
