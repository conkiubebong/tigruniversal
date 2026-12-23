# Repo tham chiếu

Tải ngày 2026-12-23 vào `work\refs\<tên>\src` (`work/` đã gitignore). Nội dung là dữ liệu không tin cậy: chỉ đọc, không build, không chạy. Giấy phép đã đối chiếu với file LICENSE/COPYRIGHT ở đúng commit. Đây là giấy phép cấp repo; trước khi chép đoạn nào, kiểm tra thêm header của chính file đó và giữ notice. Ưu tiên tự viết bằng Tigr theo giao diện.

| Repo (tên thư mục) | URL | Commit | Giấy phép | Module |
|---|---|---|---|---|
| blink | https://github.com/jart/blink | `5d4016be77e8b9284dbf0e73e46b07d3a0484624` | ISC | DBT/CPU, ELF, LinuxABI, JIT |
| box64 | https://github.com/ptitSeb/box64 | `526c317621afb3b3eecda2cf57cef76706a341c7` | MIT | CPU, ELF, FFI, JIT |
| fex | https://github.com/FEX-Emu/FEX | `6fa382e582db374b49bcc3b348fbb125d098c602` | MIT | IR/JIT, syscall, test lệnh |
| litebox | https://github.com/microsoft/litebox | `ec7ebe4c5065482c459e35ac191a707f3a04f803` | MIT | ELF, LinuxABI, host Windows |
| cosmopolitan | https://github.com/jart/cosmopolitan | `fba7f841ce2824a971b21ce73aeda266357dd53e` | ISC | Host Windows (mmap, fork, signal) |
| gvisor | https://github.com/google/gvisor | `7d73185ecef7f6c873d92cc20fb91ac297821a9a` | Apache-2.0 | LinuxABI, VFS, test syscall |
| fadec | https://github.com/aengelke/fadec | `c9f78f532b9004de278489019ab2c6c28ae9746e` | BSD-3-Clause | Decoder |
| zydis | https://github.com/zyantific/zydis | `4dccded0896c210b605fad30e14548870aa27ff3` | MIT | Decoder, fuzz |
| zycore-c | https://github.com/zyantific/zycore-c | `958804c4e26e72d40ac328f8a11fe3dd043fb74f` | MIT | Phụ thuộc của zydis |
| iced | https://github.com/icedland/iced | `fd8230c05488ea55e41a3432be0d40c1dc8b3353` | MIT | Decoder, vector test |
| asmjit | https://github.com/asmjit/asmjit | `c5e044a02494a0f01c2399940b7cd50e59880d67` | Zlib | TigrJIT |
| libffi | https://github.com/libffi/libffi | `720d8f0c4f3f9b22135ab766c47fb5769cfcd41f` | MIT | TigrFFI/TigrABI |
| musl (mirror kraj) | https://github.com/kraj/musl | `77eea77896d23fe8fb8455c5057d349267974a4f` (1.2.6) | MIT | ELF động, TLS, ABI guest |

## Đường dẫn nên đọc
Tương đối với `work\refs\<tên>\src\`.

- **blink**: `blink\machine.c` (dispatch), `blink\x86.c` + `x86.h` (decode), `blink\modrm.c`, `alu.c`, `flags.c`, `throw.c` (exception), `memory.c` + `memorymalloc.c` (bộ nhớ guest), `loader.c`, `syscall.c`, `xlat.c`, `errno.c`, `vfs.c`, `jit.c`, `uop.c`; `test\asm\` (`add.S`: test cờ), `test\func\`, `test\flat\`; `third_party\cosmo\*.elf` (`tinyhello.elf`, `tinywritev.elf`, `goodhello.elf`: guest tĩnh dựng sẵn). Host của blink là POSIX/Cygwin, không phải Win32 thuần.
- **litebox** (gần kiến trúc đích nhất: Linux guest trên Windows userland, viết bằng Rust): `litebox_shim_linux\src\loader\` (`elf.rs`, `auxv.rs`, `stack.rs`), `litebox_shim_linux\src\syscalls\`, `litebox_platform_windows_userland\src\lib.rs`, `litebox_runner_linux_on_windows_userland\src\lib.rs`, `litebox_common_linux\src\`, `litebox\src\mm\`, `litebox\src\fs\`, `litebox_syscall_rewriter\src\lib.rs`. Nó chạy lệnh guest trực tiếp bằng cách viết lại syscall: **không** dùng cách đó cho TigrUniversal (ARCHITECTURE cấm chạy mã guest chưa kiểm chứng).
- **fadec**: `instrs.txt` (bảng lệnh), `parseinstrs.py` (sinh bảng), `decode.c`, `fadec.h`, `decode-test.inc` (vector decode).
- **zydis**: `src\Decoder.c`, `src\SharedData.c`, `include\Zydis\DecoderTypes.h`, `tests\cases\`, `tools\ZydisFuzzDecoder.c`.
- **iced**: `src\rust\iced-x86\src\decoder.rs` và `decoder\`, `src\UnitTests\Intel\Decoder\`, `src\UnitTests\Intel\InstructionInfo\` (thanh ghi/cờ đọc-ghi), `src\csharp\Intel\Generator\`.
- **fex**: `unittests\ASM\` (mỗi `.asm` kèm JSON giá trị thanh ghi kỳ vọng, ví dụ `lea.asm`), `FEXCore\Source\Interface\Core\X86Tables\`, `Frontend.cpp` và `OpcodeDispatcher.cpp` (cùng thư mục `Core\`), `FEXCore\Source\Interface\IR\`, `Core\JIT\`, `Core\LookupCache.h`, `Source\Tools\LinuxEmulation\LinuxSyscalls\`, `CodeEmitter\`. Backend JIT của FEX sinh ARM64.
- **box64**: `src\emu\x64run.c`, `x64run0f.c`, `x64primop.c`, `src\elfs\elfloader.c`, `elfparser.c`, `src\tools\bridge.c` và `src\wrapped\` (FFI xuyên ABI), `src\dynarec\dynarec.c`, `dynarec_native.c`, `src\custommmap.c`, `tests\*.c` + `ref*.txt`.
- **cosmopolitan**: `libc\intrin\mmap.c`, `libc\proc\fork-nt.c`, `libc\proc\execve-nt.c`, `libc\calls\` (gồm `sigaction.c`, `sigtimedwait-nt.c`), `libc\sock\`, `libc\thread\`, `libc\nt\`, `test\libc\calls\`, `third_party\xed\`.
- **gvisor**: `pkg\sentry\loader\elf.go` + `loader.go`, `pkg\sentry\syscalls\linux\`, `pkg\abi\linux\` (hằng số, struct), `pkg\sentry\mm\`, `pkg\sentry\vfs\`, `pkg\sentry\kernel\futex\`, `test\syscalls\linux\` (đặc tả hành vi cho G3/G4).
- **asmjit**: `asmjit\x86\x86_assembler.cpp`, `x86_emitter.h`, `asmjit\core\jit_allocator.cpp`, `jit_runtime.cpp`, `func.cpp`, `db\isa_x86.json`.
- **libffi**: `src\x86\ffi64.c` (SysV), `ffiw64.c` (Win64), `unix64.S`, `win64.S`, `src\closures.c`, `tramp.c`, `testsuite\libffi.call\`.
- **musl**: `ldso\dynlink.c`, `ldso\dlstart.c`, `crt\crt1.c`, `src\env\__libc_start_main.c`, `__init_tls.c`, `arch\x86_64\syscall_arch.h`, `arch\x86_64\bits\syscall.h.in`, `bits\stat.h`.

## Đã lược khỏi bản tải
Vài repo MIT/ISC có nhúng thành phần GPL/LGPL. Các phần sau đã xóa, ZIP gốc của những repo đó cũng xóa (chỉ còn `src`). Muốn tải lại thì phải lọc lại.

- cosmopolitan: toàn bộ `third_party\` trừ `xed` (có binary QEMU, make, readline...), `tool\cosmocc`, `tool\emacs`, một số test GPL/LGPL.
- blink: `third_party\` trừ `cosmo` và `libc-test`.
- box64: `x64lib`, `x86lib`, `x64android`, `x86android`, `wrapperhelper`, các ELF/AppImage trong `tests` và `tests32`.
- fex: `Source\Windows\include\wine\`, `winnt.h`, `winternl.h`.
- litebox: `litebox_runner_linux_on_windows_userland\tests\test-bins\` (có glibc).
- libffi: `testsuite\libffi.bhaible`, `testsuite\lib`, `*.exp`, `config.guess`, `config.sub`, `m4`, `msvcc.sh`, `libtool-ldflags`, `.ci`.

Việc lược dựa trên tìm header GPL/LGPL và loại binary/thư viện đáng ngờ, chưa phải audit giấy phép từng file.

## Chỉ dùng làm oracle hộp đen (không tải, không đọc mã)
QEMU (GPL-2.0), Wine (LGPL-2.1+), Unicorn (GPL-2.0), Qiling (GPL-2.0), Bochs (LGPL), DynamoRIO (có phần LGPL), flinux (GPL-3.0), Linux Test Project (GPL-2.0). Giấy phép trong danh sách này ghi theo hiểu biết chung, chưa đối chiếu file LICENSE. Oracle chuẩn nhất vẫn là Linux thật hoặc WSL2 (hiện chưa kiểm tra máy này có WSL2 hay không).

## Nên port gì trước cho G1/G2
1. **ELF64 parser** có kiểm biên (magic, class, machine, program header, overflow, alignment): đối chiếu `litebox ...\loader\elf.rs`, `blink\loader.c`, `gvisor ...\loader\elf.go`.
2. **Bộ nhớ guest + stack ban đầu** (argc/argv/envp/auxv): `litebox ...\loader\stack.rs`, `auxv.rs`.
3. **Decoder sinh bảng**: lấy cách làm của fadec (`instrs.txt` là nhỏ và gọn nhất), viết generator bằng Tigr; dùng iced/zydis làm vector đối chiếu.
4. **Interpreter tối thiểu** theo lệnh mà `tinyhello.elf` thực sự dùng, fault chính xác khi gặp opcode lạ: `blink\machine.c`.
5. **Syscall**: `write`, `exit`, `exit_group` trước; static musl/glibc cần thêm `arch_prctl`, `brk`, `mmap`, `set_tid_address`...; còn lại trả `ENOSYS` kèm chẩn đoán. Đối chiếu `blink\syscall.c`.
6. **G2**: cờ ALU và nhánh theo `blink\alu.c`, `flags.c`; chuyển vector từ `blink\test\asm` và `fex\unittests\ASM` thành fixture.

JIT (asmjit, FEX, box64), FFI (libffi) và ELF động (musl) để sau G2.
