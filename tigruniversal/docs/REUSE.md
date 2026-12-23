# Khả năng tái sử dụng mã Tigr hiện có

Kiểm tra ngày 2026-12-23, `DaoMai 0.2.36`, Windows x64. Kết luận dựa trên mã nguồn và ví dụ build native. Chỉ các API có trong ví dụ mục 3 là đã chạy thử; API còn lại mới đọc từ nguồn.

## 1. Cài đặt và import

Cài được bằng `daomai install <tên>` (đã chạy, nằm trong `modules/`, ghim bởi `tigr.modules.lock`):
`tigr_elf` 0.2.1, `tigr_pe` 0.2.1, `tigr_daomaidbt` 0.2.0, `tigr_win32` 0.2.2, `tigr_process` 0.4.0, `tigr_posix` 0.1.0, `tigr_cli` 0.2.1, `tigr_binformat` 0.3.1, `tigr_bytesutil` 0.2.1.

**Cài thất bại** (chưa tìm nguyên nhân, cần sửa ở upstream):

| Module | Lỗi với `daomai install <tên>` |
|---|---|
| `tigr_fs`, `tigr_net`, `tigr_json` | `update.json does not name the requested module` |
| `tigr_thread` | `cannot read the latest GitHub release; check curl, connectivity and authentication` |

Thử URL release lấy từ `update.json` cũng không cài được. Cách đã chạy được: trỏ thẳng vào checkout cục bộ.

```powershell
daomai build app.tg -o app.exe --path E:\github\tigr_fs --path E:\github\tigr_net --path E:\github\tigr_json --path E:\github\tigr_thread
```

Cách này không ghim phiên bản hay SHA-256. Checkout có thể khác bản release.

FFI, `mem` và thread chỉ chạy ở bản build native, không chạy bằng `daomai run`.

## 2. Đánh giá từng module

Ký hiệu: **DÙNG** = dùng nguyên; **MỞ RỘNG** = bổ sung ở upstream; **KHÔNG** = không phù hợp.

### Loader và định dạng

| Module (đường dẫn) | API public dùng được | Kết luận và lý do |
|---|---|---|
| `E:\github\tigr_elf` (`from elf import`) | `parse_elf32(data: list[u8]) -> ElfFile{entry, machine, segments}`; `Segment{vaddr, mem_size, flags, data}`; `PT_LOAD`, `EM_RISCV` | **MỞ RỘNG.** Chỉ ELF32 LE, từ chối ELF64 (đã thử). Chỉ đọc PT_LOAD; không có `p_align`, PT_INTERP, PT_DYNAMIC, PT_TLS, relocation. Thêm ELF64 vào đây, không tạo module trùng. |
| `E:\github\TigrREV\engine` (`binary.tg`, `elf_dependencies.tg`, `elf_exports.tg`) | `inspect_elf(list[int]) -> BinaryInfo`; `read_elf_dependencies(data)`; `read_elf_exports(data, wide)`; `read_u16/32/64` | **KHÔNG** dùng làm loader: phục vụ phân tích tĩnh, `binary.tg` không thấy xử lý PT_LOAD. Tham khảo cách đọc dynamic segment và ELF64. |
| `E:\github\tigr_pe` (`from pe import`) | `pe_new(subsystem)`, `pe_add_import/_rdata/_data/_bss`, `pe_layout`, `pe_emit(pe, code, entry_offset)`, `pe_verify(image) -> list[str]` | **MỞ RỘNG** (wave 5). Mạnh về ghi và kiểm tra PE32+. API public không có loader trả về section, import, relocation. |
| `E:\github\tigr_binformat` (`from binformat import`) | `get_u8..get_u64_le/_be`, `get_i*`, `put_*`, `u64_less`, `wrap_add64/sub64/mul64`, `shl64`, `shr64_logical` | **DÙNG** cho số học không dấu 64 bit trong CPU và ELF64 (đã thử `get_u64_le`). Dữ liệu là `list[int]`; vùng `list[u8]` nên dùng `buf.read_u64_le()` sẵn có của compiler. |
| `E:\github\tigr_bytesutil` (`from tigr_bytesutil import`) | `bytes_to_hex`, `hex_to_bytes`, `u16le_at`, `u32le_at`, `u64le_checked_at`, `append_u32le/u64le` | **DÙNG** nếu cần (dependency của `tigr_pe`). Phần đọc số trùng với built-in. |
| `E:\github\tigr_bytes` | `Buffer`, `u64le_at`, varint | **KHÔNG** cần: trùng built-in và `binformat`. |

### CPU và JIT

| Module | API | Kết luận |
|---|---|---|
| `E:\github\tigr_daomaidbt` (`from daomaidbt import`) | `GuestMemory(size)`: `load`, `read/write_u8/u16/u32`, `map_mmio`; `Cpu(mem, entry).step()`; bộ giải mã RV32I | **KHÔNG** cho x64: địa chỉ u32, bộ nhớ phẳng từ 0, không quyền trang, không u64. Chỉ tham khảo cấu trúc interpreter. |
| `E:\github\TigrREV\architectures\x86_64.tg` (`from architectures.x86_64 import`) | `decode_one(data: list[int], offset, address) -> Instruction{address, size, mnemonic, operands: str, operand_bits, address_*}`; `decode_block(data, offset, address, count, byte_limit)`; `modrm_memory(...)` | **KHÔNG** làm decoder của CPU. Tập lệnh rất hẹp, toán hạng là chuỗi. Đã thử: `add rax,rbx` và `div rcx` trả về `db`. Dùng được làm tham khảo ModRM/SIB. Giấy phép MIT/Apache-2.0. |
| `E:\github\Tigr\compiler\native\win_x64.tg` (`from win_x64 import X64Asm`) | `X64Asm(base_rva)`: `code: list[int]`, `b`, `imm32/64`, `new_label`, `bind`, `rel32_to`, `resolve`, `rex`, `modrm_rr`, `mem`, `mov_ri`, `mov_rr`, `load`, `store`, `alu_rr`, `alu_ri`, `imul_rr`, `shift_*`, `lock_cmpxchg`, `mfence`... | **MỞ RỘNG**: tách thành module upstream cho TigrJIT. Đã thử sinh mã và chạy được. Hiện là nội bộ compiler, API không cam kết ổn định. |
| Compiler built-in `mem` | `mem.map/protect/unmap` (prot 1=R, 2=W, 4=X), `mem.atomic_load/store/add/cas`, `mem.fence`, `mem.thread_create/join`; `@extern("C", indirect=True)`; `@callback("C")` | **DÙNG.** W^X: map RW, ghi, protect RX, gọi: đã thử. Tài liệu: `E:\github\Tigr\docs\ffi.md`. |

### Host Windows

| Module | API | Kết luận |
|---|---|---|
| `E:\github\tigr_win32` | `win32.file`: `open_read`, `create`, `open_append`, `File.read/write/read_block/write_block/seek/size/flush/close`, `read_range`, `write_all`, `list_dir`, `make_dirs`, `write_atomic`; `win32.path`: `join`, `full_path`, `temp_dir`, `module_path`; `win32.clock`: `sleep_ms`, `mono_millis`, `unix_millis`, `Deadline`; `win32.random`: `random_bytes`, `random_u64`; `win32.errors`: `last_error`, `error_text`; `win32.console`: `write_stderr`, `write_stdout`; `win32.process`: `spawn`, `Child`, `run` | **DÙNG.** Thiếu cho VFS: mở file với access/share/disposition tùy ý (RDWR), mapping file. Bổ sung ở upstream. |
| `E:\github\tigr_fs` (`import tigrfs_windows as fs`; `from tigrfs.types import FsError`) | `stat`, `lstat`, `read_dir`, `walk`, `read_range`, `write_range`, `truncate`, `create_dir_all`, `remove_all`, `rename_path`, `write_atomic`, `real_path`, `read_link`, `make_symlink`, `free_space`; phần thuần `from tigr_fs import clean, is_local, join, rel` | **DÙNG** cho manifest, artifact, metadata. API theo path, không có handle nên không đủ làm FD table guest. `is_local` không tự chống thoát qua symlink hay junction. |
| `E:\github\tigr_thread` (`from tigr_thread import`) | `Thread.start(entry, arg)`, `join()`; `spawn(entry, arg)`, `join(t)` | **DÙNG** cho thread cơ bản. Không có mutex, event, futex. Object Tigr không thread-safe (refcount không atomic): chỉ truyền địa chỉ `mem` giữa các thread. Bản `E:\github\tigr-thread` có thêm `ThreadGroup` nhưng không phải bản cài đặt; không dùng song song. |
| `E:\github\tigr_net` (`from tigr_net import`) | `listen`, `dial`, `listen_packet`, `dial_udp`; `Conn.read/write/read_full/set_opt/shutdown_write/close`; `Listener.accept/try_accept`; `Poller`, `READABLE`, `WRITABLE`, `wait_fd`; `err_name` | **DÙNG** cho backend socket. Lỗi là mã `NET_E_*`, không phải errno Linux. Không có ngữ nghĩa epoll (edge-trigger, oneshot) hay IOCP. |
| `E:\github\tigr_winsock` | `ws_connect`, `ws_listen`, `WsPoller` | **KHÔNG**: chỉ IPv4 TCP, `tigr_net` bao trùm. |
| `E:\github\tigr_process` | `from proc_command import ProcCommand, ProcResult`; `from proc_windows import proc_spawn, proc_run, ProcChild`; builder `add_args`, `env_clear`, `env_set`, `current_dir`, `input`, `limit_output`, `timeout`; `ProcChild.pump/kill/wait/result` | **MỞ RỘNG.** Đủ cho worker: timeout, giới hạn output, job object kill-tree. Không có quota RAM/CPU và restricted token. `from process import` chỉ là parser snapshot, không spawn. |
| `E:\github\tigr_posix` (`from posix import`) | `posix_open/read/write/close`, `posix_pipe2`, `posix_poll`, `posix_errno_name`... | **KHÔNG** cho host Windows (binding libc Linux). Dùng cho host Linux ở wave 4. |

### CLI, JSON, MCP

| Module | API | Kết luận |
|---|---|---|
| `E:\github\tigr_json` | `from tigr_json import parse_object(src, max_bytes, max_depth), parse_array`; `JsonObject.has/raw/text/integer/boolean`; kiểm tra `error_code`. Cây giá trị: `tigr_json_value`: `sj_parse`, `sj_parse_bytes`, `sj_get`, `sj_has`, `sj_set`, `sj_push`, `sj_dumps` | **DÙNG.** Có giới hạn kích thước và độ sâu. Trích `id` bằng `raw("id")` giữ nguyên kiểu. |
| `E:\github\tigr_cli` (`from cli import`) | `Command.add_arg/add_option/add_subcommand`, `parse(root, argv) -> ParseResult{command_path, args, options, remaining}`, `format_help`, `make_argv` | **DÙNG** (đã thử option). `add_subcommand` không trả về command con. |
| `E:\github\tigr-anything\mcp` | `main.tg` (vòng đọc frame 64 KiB); `session.tg`: `McpSession.handle(line) -> str`, `rpc_error(id, code, msg)`; `windows\mcp_stdin.tg`: `prepare_input()`, `read_byte()`; `..\tooling\json_wire.tg`: `utf8_line`, `utf8_bytes`, `framed_object`, `json_string` | **MỞ RỘNG.** MCP stdio server viết bằng Tigr, sát `mcp\SPEC.md` nhất. Không phải module cài được, tool catalog viết cứng. Nên tách transport và lifecycle thành module upstream. MIT/Apache-2.0. |
| `E:\github\DaoMaiVM\control\mcp_protocol.tg` (và `mcp_{windows,linux,macos}_protocol.tg`) | Handler JSON-RPC không gắn transport | **KHÔNG** import: gắn chặt `VmBroker`. Chỉ tham khảo. Không thấy file LICENSE ở gốc repo. |
| `E:\github\tigr_daomaiui\daomaiui\debug\mcp` | `main.tg`, `mcp_stdin.tg` | **KHÔNG**: MCP inspector cho UI, chỉ tham khảo. |

Lưu ý: phiên bản trong `CATALOG.md` đã cũ (ví dụ `tigr_net` ghi 0.3.7, `update.json` cục bộ ghi 0.3.12). Không thấy file LICENSE ở gốc `tigr_fs`, `tigr_net`, `tigr_thread`, `tigr_win32`, `tigr_process`, `tigr_json`; cần xác nhận trước khi phân phối.

## 3. Ví dụ đã build và chạy

Lõi module cài bằng `daomai install`:

```tigr
from elf import parse_elf32
from cli import Command, ParseResult, parse
from binformat import get_u64_le
from daomaidbt import GuestMemory
```

Host Windows và worker (in `[2, 3]`, `True`, `hi`):

```tigr
from win32.file import write_all, read_range
from win32.path import join, temp_dir
from proc_command import ProcCommand, ProcResult
from proc_windows import proc_run

def main() -> None:
    p: str = join(temp_dir(), "tu_reuse_probe.bin")
    write_all(p, [1, 2, 3, 4])
    print(read_range(p, 1, 2))
    cmd: ProcCommand = ProcCommand("cmd.exe")
    cmd.add_args(["/c", "echo hi"])
    cmd.timeout(5000)
    cmd.limit_output(4096)
    r: ProcResult = proc_run(cmd)
    print(r.success())
    print(r.out_text())

main()
```

Module dùng `--path` cùng thread và mã thực thi (in `True`, `ping 7`, `1`, `OK OK`, `42`):

```tigr
import tigrfs_windows as fs
from tigr_net import Conn, Listener, listen, dial, err_name
from tigr_json import JsonObject, parse_object
from tigr_thread import Thread, spawn
import mem

@callback("C")
def worker(arg: int) -> int:
    mem.atomic_add(arg, 1)
    return 0

@extern("C", indirect=True)
def call0(code: int) -> i32:
    pass

def main() -> None:
    print(fs.exists("."))
    o: JsonObject = parse_object("{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"ping\"}", 65536, 16)
    print(o.text("method", "") + " " + o.raw("id", ""))
    cell: int = mem.alloc(8)
    t: Thread = spawn(callback_address(worker), cell)
    t.join()
    print(mem.atomic_load(cell))
    mem.free(cell)
    ln: Listener = listen("127.0.0.1:0", 4)
    c: Conn = dial("127.0.0.1:" + str(ln.addr().port), 3000)
    print(err_name(ln.err) + " " + err_name(c.err))
    c.close()
    ln.close()
    page: int = mem.map(4096, 3)
    mem.write_u8(page, 184)          # mov eax, 42
    mem.write_u32(page + 1, 42)
    mem.write_u8(page + 5, 195)      # ret
    mem.protect(page, 4096, 5)
    print(int(call0(page)))
    mem.unmap(page, 4096)

main()
```

Cũng đã build: `X64Asm` với `--path E:\github\Tigr\compiler\native` (in `1234`); đọc stdin MCP với `--path E:\github\tigr-anything\mcp\windows --path E:\github\tigr-anything\tooling --path E:\github\tigr_json`; và một chương trình gộp `tigrfs_windows`, `win32.file`, `proc_windows`, `tigr_net`, `tigr_thread` (không xung đột khai báo `@extern` ở các hàm đã gọi).

## 4. Phần chưa có, phải viết

Phạm vi tìm: các module nêu trên và một lượt quét `E:\github`. Lượt quét toàn cục bị hết giờ, nên "chưa có" nghĩa là chưa tìm thấy.

1. **ELF64 loader**: program header đầy đủ, ET_EXEC/ET_DYN, PT_INTERP, PT_TLS, dynamic, relocation x86-64, kiểm tra tràn số.
2. **Guest address space x64**: địa chỉ 64 bit, mmap/munmap/mprotect, quyền R/W/X theo trang, fault chính xác, theo dõi ghi vào trang mã. `mem.map` không cho chọn địa chỉ; cần dịch địa chỉ hoặc gọi `VirtualAlloc` qua `@extern`.
3. **Decoder x64 đầy đủ** (prefix, REX, VEX, ModRM/SIB, toán hạng có kiểu) và **interpreter** (GPR, RFLAGS, SSE/x87, exception).
4. **IR, verifier, code cache, block dispatch** cho JIT.
5. **Bắt lỗi phần cứng** (Vectored Exception Handling): không thấy trong tài liệu compiler. Chưa thử `@callback("C")` làm handler; cần probe ở wave 0.
6. **Mô hình thread guest**: runtime Tigr không thread-safe; cần thiết kế trạng thái trong raw memory hoặc sửa compiler. Cần thêm mutex, event, futex (`WaitOnAddress`), TLS.
7. **Linux ABI**: dispatcher syscall, errno và flag, layout struct, stack argc/argv/envp/auxv, signal, clock, process ảo, fork/exec.
8. **VFS**: mount, rootfs, ngữ nghĩa path và quyền Linux, FD table, pipe, chống thoát sandbox qua symlink/junction.
9. **Adapter epoll** trên IOCP hoặc poll.
10. **Sandbox worker**: quota bộ nhớ và CPU (`SetInformationJobObject`), restricted token, chặn mạng và filesystem.
11. **MCP của dự án**: 7 tool `universal_*`, manifest fixture theo allowlist, kiểm tra schema, trạng thái PASS/FAIL/SKIP, run store, JUnit. Transport hiện có đọc tuần tự, chưa hủy được request đang chạy khi timeout.
12. **FFI xuyên ABI** (SysV sang Win64, trampoline, TLS) và **loader Mach-O** (wave 3 và 5).
