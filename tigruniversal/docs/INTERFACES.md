# ADR và interface (G1/G2)

## Quyết định
1. **Guest không bao giờ chạy trực tiếp.** G1/G2 chỉ dùng interpreter; không viết lại syscall trong mã guest.
2. **Bộ nhớ guest** là vùng `mem.alloc` + bảng region (`tu_gmem.tg`), không dùng `list[u8]` (8 byte/phần tử). Địa chỉ guest độc lập với con trỏ host. Tra region tuyến tính; thêm TLB khi có số đo.
3. **Không `raise` và không trap vì dữ liệu guest.** Lỗi trả về bằng mã dừng hoặc chuỗi lỗi. Index ngoài phạm vi là trap không bắt được: kiểm biên trước.
4. **Số 64 bit** lưu dạng bit pattern trong `int`. `+ - * <<` trap khi tràn: dùng `u64` + `.wrapping_*`, hoặc xử lý dấu riêng. Không dùng `u128` (rò bộ nhớ, xem CAPABILITIES.md). `op == u8(0)`, không phải `op == 0`.
5. **Một guest thread** cho tới G4.
6. **ELF64** nằm trong dự án này; đưa lên `tigr_elf` khi API ổn định (không sửa repo anh em trong lúc này).
7. Layout module chuẩn (LAYOUT.md): thư viện `tigruniversal/`, file nội bộ `tu_*` (compiler cấm trùng tên module), CLI ở `cli/main.tg`.

## File và chủ sở hữu
| File | Nội dung | Chủ |
|---|---|---|
| `tigruniversal/tu_types.tg`, `tigruniversal/tu_gmem.tg` | contract (đã có test) | Lead |
| `tigruniversal/tu_interp.tg` (+ `tigruniversal/tu_decode.tg`) | decoder, interpreter | CPU |
| `tigruniversal/tu_elf64.tg`, `tigruniversal/tu_linux.tg`, `cli/main.tg` | loader, stack, syscall, CLI | Loader/ABI |
| `tests/fixtures/`, `tests/run_tests.ps1`, `mcp/*.tg` | fixture, oracle, MCP | QA |

## CPU
```
def tu_step(cpu: TuCpu, m: TuMem) -> int          # TU_OK hoặc mã dừng
def tu_run(cpu: TuCpu, m: TuMem, max_insns: int) -> int
```
- `TU_SYSCALL`: `rip` đã qua lệnh `syscall`, `rcx` = rip đó, `r11` = rflags.
- Fault: `rip` trỏ vào lệnh lỗi, thanh ghi chưa đổi; `TU_FAULT_PAGE` đặt `cpu.fault_addr`; `TU_FAULT_UNDEF` ghi byte lệnh vào `cpu.fault_info`.
- `cpu.insns` đếm lệnh đã hoàn thành.

## CLI
```
tigruniversal inspect <elf> [--json]
tigruniversal check <elf>
tigruniversal run [--engine interp] [--max-insns N] <elf> [guest args...]
tigruniversal test --suite smoke --json      # do QA/tests thực hiện
```
- `inspect --json`: `{"class":64,"type":"EXEC|DYN","machine":"x86-64","entry":N,"interp":""|path,"segments":[{"vaddr":N,"memsz":N,"filesz":N,"flags":"r-x"}]}`
- `check`: exit 0 nếu nạp được.
- `run`: stdout/stderr của guest giữ nguyên; chẩn đoán của runtime ra stderr, tiền tố `tu: `. Exit = exit code guest; 2 sai cú pháp; 125 không nạp được; 139 page fault/GP; 132 lệnh không hỗ trợ; 136 lỗi chia; 124 hết `--max-insns`.

## Build
```
daomai build cli\main.tg -o work\bin\tigruniversal.exe --path . --release
```

## FP/SIMD (ADR, CPU)
**Quyết định.** Ngữ nghĩa x87, MMX, SSE, SSE2 do chính CPU host thực hiện qua stub sinh lúc chạy (`tu_fp_stub.tg`), không mô phỏng lại bằng Tigr.
- Stub chỉ ghép từ byte cố định và đúng một lệnh thuộc whitelist (tiền tố, opcode, ModRM do runtime chọn); byte duy nhất lấy từ guest là imm8 đã kiểm. Toán hạng nằm trong scratch riêng. Vùng mã W^X.
- Mọi truy cập bộ nhớ guest do interpreter làm: page fault chính xác (ghi nhiều byte kiểm hết trước khi ghi), dạng aligned sai căn lề là `#GP`; fault không đổi thanh ghi, XMM hay x87.
- Lệnh chuyển dữ liệu (MOV*) làm thẳng trong Tigr.
- Trạng thái guest trong `TuCpu`: `xmm` (32 từ), `mxcsr`, `fpu` (ảnh FSAVE 108 byte: x87 + MMX). Stub `FRSTOR` → lệnh → `FNSAVE`. Ảnh xếp theo thứ tự ST(i): đổi TOP bằng tay phải xoay thanh ghi. FIP/FDP luôn là 0.
- Trả host: MXCSR và control word x87 được khôi phục, stack x87 rỗng (Win64/SysV).
- Exception FP **unmasked** không giao cho guest: stub luôn mask trên host; nếu lệnh bật cờ mà guest đã unmask thì dừng `TU_FAULT_UNDEF` kèm lý do, trạng thái không đổi. Ngoại lệ biên: underflow unmasked với kết quả tiny chính xác không bị phát hiện ở SSE.
- Phần phụ thuộc host chỉ ở `tu_fp_host.tg`: cấp/bảo vệ trang (`mem.map/protect`) và cách vào stub (Win64 nhận scratch ở RCX; host SysV thêm `mov rcx, rdi`). Chỉ host x86-64; ARM64 cần cách khác.
- `CPUID` (`tu_fp_cpuid.tg`) chỉ báo tính năng đã có: mức x86-64-v3 (SSE3, SSSE3, SSE4.1/4.2, POPCNT, MOVBE, XSAVE/OSXSAVE, AVX, F16C, FMA, AVX2, BMI1/2, LZCNT), XCR0 = 7, vùng XSAVE chuẩn 832 byte. Không AVX-512, AES, PCLMULQDQ, RDRAND, XSAVEOPT/XSAVEC. `TU_HWCAP` = EDX lá 1 (dùng cho `AT_HWCAP`). `RDTSC` dựa trên số lệnh đã chạy (đơn điệu, tất định).
- SSE3 trở lên (`tu_sse4`, `tu_avx`, `tu_bmi`): phép số nguyên tính bằng Tigr; phép FP của VEX chạy từng làn 128 bit qua stub SSE cũ; FMA, ROUND, so sánh, F16C tính bằng phần mềm. Interpreter vì vậy không đòi AVX ở host. `TuCpu.ymm_hi` giữ bit 255:128; SSE cũ giữ nguyên, VEX.128 xoá.
- `dbt` (`tu_jit_vex`): lệnh VEX trong danh sách được chạy đúng lệnh đó trên host có AVX2/FMA/BMI2; mã hoá khác (kể cả sai) để interpreter xử lý.
- Cho ABI: `TuCpu.copy_fp(other)` khi tạo thread; `x_fxsave/x_fxrstor(cpu, m, addr)` (`tu_fp_x87.tg`) cho phần FXSAVE của signal frame; signal frame theo bố cục XSAVE của kernel (magic1 ở 464, header ở 512, nửa trên YMM ở 576).

## Host layer (ADR, Loader/ABI)
**Quyết định.** Mọi lời gọi HĐH host đi qua một lớp: `tu_host.tg` (mặt tiền, chọn backend) → `tu_host_windows.tg` (nơi duy nhất có `@extern` của runtime); hằng số và kiểu trung lập ở `tu_host_api.tg`. Port HĐH khác = thêm `tu_host_<os>.tg` cùng chữ ký và đổi một dòng import (kiểu `tigr_fs`: mỗi nền tảng một module). Hiện chỉ có Windows x64, không có stub.

**Quy ước lỗi:** trả về `>= 0` là thành công, âm là `TU_HOST_EIO/EPIPE/EBADF/ESPIPE/EINVAL/ENOENT/ETOOBIG`. Không handle hay mã lỗi Windows lộ ra ngoài. Stream chuẩn gọi bằng số 0/1/2.

```
host_stream_kind(stream) -> int                    # TU_STREAM_NONE/FILE/DEVICE/PIPE/TERMINAL
host_stream_read(stream, buffer, count) -> int     # 0 = hết input
host_stream_write(stream, buffer, count) -> int    # có thể ghi thiếu
host_stream_seek(stream, offset, whence) -> int    # whence 0/1/2; chỉ file
host_terminal_size(stream, out[rows, cols]) -> int
host_random(buffer, count) -> int
host_realtime_ns() / host_monotonic_ns() / host_cpu_ns() -> int
host_sleep_ms(ms)                                  # tối đa 1 giờ mỗi lần gọi
host_process_id() -> int
host_read_file(path, limit) -> TuHostFile          # status, data (mem.alloc), size
```
`buffer` là con trỏ `mem`. Thoát tiến trình dùng `sys.exit` của Tigr.

## Process ABI (ADR, Loader/ABI)
- Một tiến trình, một thread. Thread, file system, socket: `-ENOSYS` kèm chẩn đoán.
- Signal chỉ sinh từ chính guest (`kill/tkill/tgkill`, SIGPIPE) hoặc fault CPU (SIGSEGV, SIGFPE); giao đồng bộ bằng signal frame kiểu Linux trên stack guest, trở về qua `rt_sigreturn`. Signal mặc định gây chết: exit `128+sig`.
- Futex `WAIT` không timeout trong một thread sẽ treo mãi trên Linux: runtime dừng với exit 124.
- Env guest rỗng trừ khi có `--env K=V`.
- `TuMem` tra region bằng tìm nhị phân (thay cho "tra tuyến tính" ở quyết định 2).
