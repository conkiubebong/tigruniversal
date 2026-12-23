# Guest to host FFI (gate G6)

A SysV x64 guest calls Win64 functions of the host that an allowlist names. Code: `tigruniversal/tu_ffi_sig.tg` (signatures), `tu_ffi_win.tg` (loader, two generated thunks), `tu_ffi.tg` (manifest, marshalling, callbacks). Windows x64 host only.

## Allowlist
```
lib ALIAS system NAME.dll      # bare name, System32 only
lib ALIAS file PATH            # explicit opt-in; relative to the manifest
fn ALIAS NAME SIGNATURE
```
Without a manifest nothing is callable. Loading a `file` library runs its initialisation code, so a manifest is as trusted as a program. `ntdll`, `win32u`, `LoadLibrary*`, `GetProcAddress`, `GetModuleHandle*` and C++ names are refused.

## Signatures
`(params)->result`. Scalars `i8 u8 i16 u16 i32 u32 i64 u64 f32 f64`. Use fixed widths: `long` is 64 bits in the guest and 32 in the host.

| Type | Meaning |
|---|---|
| `cstr` | input string below 64 KiB |
| `in(L)`, `out(L)`, `inout(L)` | copied buffer of L bytes; L is `n`, `$k` (argument k, from 0) or a product of two |
| `{i32,f64}` | struct of scalars by value (no nesting, at most 64 bytes); also as result |
| `handle:T`, `close:T` | opaque token of type T; `close` invalidates it. As a result, `handle:T` creates one |
| `cb(...)->r` | guest function; parameters are scalars and `in(L)`, at most 6 integer and 8 floating |

Rejected: varargs, pointer results, unknown types, struct or buffer results of callbacks.

## Guest interface
| rax | Arguments | Result |
|---|---|---|
| `0x54490000` | rdi = `"ALIAS!NAME"`, rsi = the signature | binding id, `-EPERM` (not listed), `-EINVAL` (signature differs) |
| `0x54491000 + id` | SysV, with the 4th integer argument in r10 | rax / xmm0 / rdx per SysV; rcx = 0 or an errno |

A stub is `mov %rcx,%r10; mov $nr,%eax; syscall; ret`. A refused call (bad pointer 14, length 7, handle 9, id 38) does not reach the host, returns rax = 0 and reports `tu: ffi: ...` on stderr. A plain C stub discards rcx, so such a caller sees only 0.

## Guarantees and limits
- The guest never supplies or receives a host address: pointers are copies (16 MiB per buffer, 64 MiB per call), pointer callback arguments are copied to the guest stack, host pointers and handles are tokens.
- Buffers must be mapped before the call; written ones must also be non-executable. Aliasing arguments get separate copies.
- A callback works only during a host call that passed it, on the runtime's thread; later or foreign calls return 0. Foreign-thread callbacks are unsupported and unsafe to allow in a manifest.
- A fault or unsupported instruction inside a callback ends the guest (no signal delivery there) after the host call returns. Nesting limit 8.
- The runtime trusts the manifest: a wrong signature or length can corrupt or crash the runtime. The call is **in process** and outside the instruction limit and any sandbox; ARCHITECTURE's out-of-process worker is not built. Do not use a manifest for untrusted binaries.
- A struct passed by `in(L)` must have the same layout on both sides. Win32 errors (`GetLastError`) and `errno` are not forwarded.

## Tests
- `tests/unit/test_ffi.tg`: rejections, allowlist, thunks, refused calls.
- `tests/ffi/run_ffi.ps1`: `guest.c` natively in WSL against `hostlib.c`, then under the runtime (both engines) against `fixture_lib.tg` built as a DLL, `msvcrt` `qsort` and `ucrtbase` math; then refusals.
- Not covered by a differential test: floating parameters or results of callbacks (only the trampoline itself is unit tested).
