# Năng lực compiler Tigr cho emulator/JIT x64 (gate G0)

Đo ngày 2026-12-23. DaoMai **0.2.36** (`%LOCALAPPDATA%\Programs\Tigr\SelfHost\daomai.exe`), Windows 10 19045, Xeon E5-2686 v4. Nguồn đối chiếu: `E:\github\Tigr\docs\ffi.md`, `docs\reference\*`.

Chạy lại: `tests\probes\build.ps1` (`-Only p04,p20` để chọn; mặc định `--release`, thêm `--path E:\github\tigr_win32`). Exe ở `work\probes\`. p13, p15, p31 lỗi build (cố ý giữ làm repro); p09, p17, p18, p19, p23 dừng bằng lỗi lúc chạy (là kết quả đang đo). Trình biên dịch tạo `tests\probes\__tgcache__` (cache, xoá được; nên đưa vào `.gitignore`).

Ký hiệu: **OK** chạy được · **LỖI** sai/crash · **THIẾU** không có · **chưa kiểm tra**.

## Tổng hợp

| Năng lực | Trạng thái |
|---|---|
| CLI build / run | OK (`run` mặc định không có FFI/`mem`) |
| CLI test | THIẾU trong usage |
| FFI DLL, gọi qua con trỏ hàm | OK |
| Con trỏ thô, load/store | OK; `list[u8]` không đóng gói |
| u64/i64 wrap, shift, so sánh/chia unsigned | OK |
| 64×64→128 | `widening_mul` THIẾU; `u128` đúng nhưng LỖI rò bộ nhớ |
| Float f64 | OK |
| Atomics, thread, TLS (Win32) | OK |
| Exception Tigr trong nhiều thread | **LỖI** (access violation) |
| VirtualAlloc/Protect, chạy mã sinh, W^X | OK |
| Callback native → Tigr | OK |
| Bắt access violation (VEH) | OK qua FFI; `try/except` không bắt được |
| stdin/stdout nhị phân, file, exit code, argv | OK; lỗi đọc file không bắt được |
| Spawn process có timeout | OK (module `tigr_win32`) |

## 1. CLI (p01, p04)

- `daomai build x.tg -o x.exe [--release|--debug] [--path DIR]`: OK.
- `daomai run x.tg`: chạy p01 (số nguyên) giống exe. Với p04: `daomai run: unsupported instruction call mem.map 2`, exit 1. `daomai run --native x.tg`: chạy đủ.
- `daomai test` không có trong usage; gõ thử trả `daomai: no output: give -o <output> or use build --target-dir <directory>`, exit 2. `build --test NAME` (manifest): chưa kiểm tra.
- `daomai target list` có `linux-x64`, `macos-*`, `android-*`: chưa kiểm tra target nào ngoài windows-x64.

## 2. FFI, con trỏ (p03, p04, p16)

```python
import mem
@extern("C", dll="kernel32.dll")
def GetCurrentProcess() -> int:
    pass
@extern("C", indirect=True)          # tham số đầu là địa chỉ code
def call2(code: int, a: int, b: int) -> int:
    pass
```

`mem.alloc/free/copy/fill`, `mem.read_u8..u64`, `mem.write_*`, kể cả không căn lề: OK.

```
u8 136 u16 30600 u32 1432778632
unaligned 2864434397 i8 -35
bytes 239 3735928559 -1 -559038737        # bytearray read_u32_le / read_u64_le / read_i32_le
alias list[u64] 77                        # mem.address_of(list[u64])
```

Giới hạn:
- `mem.address_of(bytearray)` bị từ chối lúc build (p15): `found list[u8] (the elements of narrower lists are not stored packed by this compiler; ...)`. Khác với `docs\ffi.md` (ví dụ `mem.address_of(text)` với `list[u8]`).
- `list[u8]` tốn 8 byte/phần tử (p26): `list[u8] 10M elements: peak commit MB 76`. Truyền `list[u8]` cho `@extern` thì bị copy sang khối đóng gói mỗi lần gọi (theo thông báo trên; chi phí chưa đo). → Bộ nhớ guest phải dùng `mem.alloc`/`mem.map`, không dùng list.
- `print(u8)` không hỗ trợ: `print() of u8 is not supported`; dùng `int(x)`.

## 3. Số nguyên (p01, p21)

Toán tử thường **trap** khi tràn; dùng `.wrapping_add/sub/mul/shl/shr`, `.wrapping_into(T)`, `.cast_signed()/.cast_unsigned()`.

```
wrap_add 0            wrap_sub 4294967295     wrap_mul 1
i64_wrap -9223372036854775808
shl 8                 shr_logical 15          sar -4
ucmp True scmp False
udiv 1844674407370955161 5
floor_div -4 1        # // và % kiểu Python, KHÔNG phải idiv x86 (cắt về 0)
bits 8 63 8           # count_ones, leading_zeros, rotate_right
cast -56 4294967295
```

- Đổi `int` (bit i64) sang u64: `i64(x).cast_unsigned()`; ngược lại `int(v.cast_signed())`. `int` không có `.wrapping_into`; `u64.wrapping_from(x)` (có trong spec) báo `undefined name 'u64'`; `u64(x)` trap nếu x âm.
- **Lỗi compiler 3** (trái `type-system.md` §2.2, ONO-0412: literal `int` cạnh toán hạng fixed-width phải được nhận). Repro p31, không build được; viết `op == u8(0)`:

```python
code: list[u8] = [0, 1]
op: u8 = code[0]
if op == 0:      # operands of '==' have mixed numeric types 'u8' and 'int'; ...
    print("zero")
```
- Idiv guest phải tự xử lý dấu (cắt về 0) và trường hợp `#DE`.

## 4. 128 bit

**widening_mul: THIẾU** (p13), dù spec `type-system.md` §2.6 có:

```python
a: u64 = u64(18446744073709551615)
lo, hi = a.widening_mul(a)   # u64 has no method `widening_mul` taking 1 argument(s) of these types
```
`overflowing_add`: `returns a tuple, which the self-hosted compiler does not support yet`. `i64.widening_mul` cũng bị từ chối. `checked_*`: chưa kiểm tra.

`u128`/`i128` `*`, `//`, `%`, `>>`: kết quả đúng (p14 `4294967294 1`; p21 `-9223372036854775805 -2` / `-1 0`).

**Lỗi compiler 1: mỗi giá trị `u128` rò ~64 byte** (p25):

```python
def run(n: int) -> None:
    i: int = 0
    s: u64 = u64(0)
    while i < n:
        x: u128 = u128(u64(3))
        s = s.wrapping_add(x.wrapping_into(u64))
        i += 1
```
```
peak MB 2
after 1M u128 values 64
after 2M 125
```
Đối chứng p27 (10M phép u64): `peak MB 2`.

Chi phí mulhi (p24, release):

| Cách | Thời gian |
|---|---|
| `u128` | 1M: 2.67 s (peak 248 MB) |
| 4 phép nhân limb 32-bit bằng `u64` | 10M: 0.29 s, kết quả khớp `u128` |
| Stub máy `mov rax,rcx; mul rdx; mov rax,rdx; ret` | 10M: 0.17 s |

→ Không dùng `u128` trong interpreter. Dùng limb (hoặc stub).

## 5. Float (p02)

```
f64 4.5 0.3333333333333333
f32 bits 1036831949 widened 0.10000000149011612
nan payload kept 9221120237041090561 False
inf inf
float div0 raises float division by zero      # ZeroDivisionError, không ra inf như SSE
```
`float` = f64. f32 chỉ đọc/ghi qua `mem.read_f32/write_f32`; kiểu `f32` số học, rounding mode, MXCSR, x87, SIMD tổng quát: chưa kiểm tra.

## 6. Bộ nhớ thực thi, W^X (p04, p16)

`mem.map(n, prot)` / `mem.protect` / `mem.unmap` (1=R, 2=W, 4=X):

```python
page: int = mem.map(4096, 3)     # ghi mã bằng mem.write_u8
mem.protect(page, 4096, 5)
FlushInstructionCache(GetCurrentProcess(), page, 4096)
print(call2(page, 40, 2))
```
```
protect rw 4
protect rx 32
add 42
mulhi -2
patched sub 38          # đổi lại RW, sửa 1 byte, RX
10M indirect calls 10000000     # cả tiến trình 345 ms
```
FFI `VirtualAlloc` trực tiếp cũng OK: reserve 4 GiB, commit bên trong, `VirtualProtect`, xin địa chỉ cố định `0x400000` thành công trong lần đo này (không đảm bảo).

## 7. Thread, atomics, TLS (p05, p06, p19, p22, p28)

```python
@callback("C")
def worker(arg: int) -> int: ...
h: int = mem.thread_create(callback_address(worker), arg)
mem.thread_join(h)
# mem.atomic_load/store/add/cas, mem.fence; TLS: TlsAlloc/TlsSetValue/TlsGetValue qua @extern
```
```
atomic_add 800000
cas 800000
tls_failures 0
plain (expected racy, <=800000) 658852
```
- TLS cấp ngôn ngữ (`thread_local`): không thấy trong tài liệu. Atomics chỉ rộng 64-bit, chỉ Windows x64; thiếu 8/16/32/128-bit cho `lock` guest (cần stub JIT).
- p06 (4 thread cấp phát list/str riêng): 10/10 lần đúng. Tài liệu vẫn nói refcount không atomic → không chia sẻ object giữa thread.

**Lỗi/giới hạn 2: exception trong nhiều thread làm crash** (p19: mỗi thread `raise ValueError("t" + str(ident))` rồi `except` và `str(e)`):

```
fatal: access violation at 0x193a (offset in the program image)      # exit 0xC0000005, 10/10 lần
```
Cùng mã với 1 thread (p22): `caught_own 50000 expected 50000`. Bản rút gọn với message literal (p28, 2 thread) **không** crash 5/5 lần (`caught 200000 expected 200000`). Suy đoán (chưa xác minh): trạng thái exception là biến module toàn cục (`ffi.md`, "hidden module variables"), message cấp động bị giải phóng chéo thread. → Code chạy trong guest thread không được `raise`; trả mã lỗi.

## 8. Callback native → Tigr (p07)

```python
@callback("C")
def helper(x: int) -> int:
    return x * 3 + 1
mem.write_u64(page + 6, callback_address(helper))   # sub rsp,40; mov rax,imm64; call rax; add rsp,40; ret
```
```
sorted -1 2 5 9 calls>0 True      # msvcrt qsort
jit->tigr 40
```
Chỉ nhận tham số vô hướng. Exception thoát khỏi callback sẽ kết thúc tiến trình (theo tài liệu, chưa kiểm tra).

## 9. Lỗi phần cứng và exception (p08, p09, p17, p29)

`try/except` không bắt được access violation (p09):
```
before
fatal: access violation at 0x138b (offset in the program image)    # exit -1073741819
```

**VEH qua FFI: OK.** `AddVectoredExceptionHandler(u32(1), callback_address(on_fault))`; trong handler: `record = mem.read_u64(p)`, `ctx = mem.read_u64(p+8)`, mã ở `record+0`, loại truy cập `record+32`, địa chỉ lỗi `record+40`, `Rip` ở `ctx+248`; ghi Rip mới rồi `return i32(-1)`.
```
load fault: ret -2 code 3221225477 kind 0 addr_ok True rip_ok True
write to RX: ret -2 kind 1 addr_ok True
div0: ret -2 code 3221225620
ud2: ret -2 code 3221225501
faults handled 10004
```
p29: 2 thread × 10000 fault, 5/5 lần sống sót (bộ đếm không atomic thiếu 1 ở 2 lần, đúng dự kiến). Phục hồi ở đây dựa vào fault tại lệnh đầu của stub (stack chưa đổi); JIT thật cần bảng host-RIP → guest-RIP. Handler chỉ nên dùng `mem.*`. Fault xảy ra trong mã Tigr (không phải mã JIT) phục hồi: chưa kiểm tra.

Exception trong exe: `ZeroDivisionError` và `raise` bắt được; **index ngoài phạm vi là trap, không bắt được** (exit 70):
```
caught ZeroDivisionError integer division or modulo by zero
caught raise custom
trap: index out of range
```
Đúng tài liệu (chỉ `build --lib` mới đổi trap thành exception).

## 10. I/O (p10, p11, p18, p23, p30)

- stdin/stdout nhị phân: FFI `GetStdHandle(u32(4294967286 /*in*/ | 4294967285 /*out*/))` + `ReadFile`/`WriteFile`. Vào `00 01 0A 0D 0A 1A FF 80 41 00` → ra y hệt.
- `fs.write_bytes(path, list[int])`, `fs.read_bytes`, `fs.exists`: `fs roundtrip 10 True exists True`.
- `print`/`eprint` xuống dòng bằng LF (`97 10`). `eprint` chỉ nhận 1 đối số `str`.
- `sys.argv`, `sys.exit(37)`: `arg a b` / `arg -x` / exit 37.
- File thiếu: **trap, không bắt được** bằng `except OSError` (exit 70), cả trong `run`: `trap: cannot open file: no_such_file.bin`. `native-strings.md` ghi là trap. → Kiểm tra `fs.exists` trước, hoặc dùng `CreateFileW` (module `tigr_win32`).
- stdin qua `sys.stdin`, file lớn/seek/mmap: chưa kiểm tra.

## 11. Spawn có timeout (p12)

```python
from win32.process import run          # --path E:\github\tigr_win32
a: list[str] = ["/c", "exit 7"]
print("cmd exit", run("cmd.exe", a, 5000))
b: list[str] = ["-n", "10", "127.0.0.1"]
print("ping with 300ms timeout", run("ping.exe", b, 300))
```
```
cmd exit 7
ping with 300ms timeout -1      # -1 = đã kill
```
`run` không capture output; capture stdout con: chưa kiểm tra. Socket, IOCP, clock đơn điệu cấp ngôn ngữ (đã dùng `QueryPerformanceCounter`): socket/IOCP chưa kiểm tra.

## 12. Hiệu năng vòng dispatch (p20)

Chương trình guest 5 lệnh × 10M vòng = 50M dispatch, chuỗi `if/elif` theo opcode. ns/dispatch, release 2 lần chạy (máy ảo/Xeon, nhiễu ±20%):

| Biến thể | release | debug (1 lần) |
|---|---|---|
| `list[int]` regs + code | 3.5 / 2.8 | 5.3 |
| `list[u64]` wrapping, code `list[u8]` | 3.5 / 3.1 | 6.0 |
| `mem.alloc` thô (regs + code) | 3.4 / 3.4 | 3.5 |
| `class Cpu` (self.regs, cờ ZF) | 4.1 / 4.4 | 6.2 |
| Cùng vòng lặp bằng mã máy (mốc) | 0.11 / 0.13 | 0.10 |

Interpreter tối giản ≈ 230–350M dispatch/s; chậm hơn native ~25–40 lần trên ví dụ này (decoder x64 thật sẽ chậm hơn nữa). Dispatch bằng bảng con trỏ hàm: chưa đo.

## Ảnh hưởng tới các gate

- **G1:** không có blocker. Phải tự kiểm biên khi parse ELF (trap không bắt được); tránh `list[u8]` cho ảnh lớn; bọc lỗi file.
- **G2:** không có blocker. Tự viết mulhi/idiv 128÷64 (không `u128` trên đường nóng), cờ, chia kiểu x86. `#PF/#DE/#UD` từ oracle native bắt qua VEH. SIMD chưa kiểm tra.
- **G4:** W^X + gọi mã + VEH đã chạy. Rủi ro: (a) không dùng exception/object Tigr chia sẻ trên guest thread; (b) thiếu atomics hẹp/128-bit → phát bằng stub; (c) "signals" bất đồng bộ (SuspendThread/APC) chưa kiểm tra.
