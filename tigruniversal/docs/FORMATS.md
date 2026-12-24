# PE32+ và Mach-O 64 (phần định dạng của wave 5)

Chỉ parse và nạp ảnh. **Không có** API Win32, không chạy được guest PE. Chạy chương trình Mach-O x86-64 (rebase/bind, shim libSystem) là việc của [DARWIN.md](DARWIN.md).

## File
| File | API |
|---|---|
| `tigruniversal/tu_pe.tg` | `tu_pe_parse(data, size) -> TuPe`: header, section, import (cả delay), base relocation, TLS |
| `tigruniversal/tu_pe_image.tg` | `tu_pe_map(pe, data, size, m, base) -> TuPeMapped`; `base = 0` là preferred base |
| `tigruniversal/tu_pe_info.tg` | `tu_pe_json(pe) -> str` |
| `tigruniversal/tu_macho.tg` | `tu_fat_parse`, `tu_fat_pick`, `tu_macho_parse`: segment, section, dylib, rpath, dylinker, entry, UUID, build version |
| `tigruniversal/tu_macho_image.tg` | `tu_macho_map(mh, data, size, m, slide) -> str` |
| `tigruniversal/tu_macho_info.tg` | `tu_macho_json`, `tu_fat_json` |

`data` là khối `mem` như `tu_elf_parse`; dữ liệu xấu đặt `error`, không trap, không raise. Map lỗi thì không còn gì được map.

## Giới hạn
- PE: chỉ PE32+ x86-64/ARM64. Relocation DIR64, HIGHLOW, ABSOLUTE; loại khác bị từ chối. Delay import kiểu cũ (dùng VA) bị từ chối. Không đọc export, resource, exception (`.pdata`), load config, bound import, CLR, dynamic relocation (DVRT).
- PE: IAT chưa bind, TLS callback chưa chạy, chưa cấp TLS index; đó là việc của ABI (dùng `TuPeImport.iat_rva`, `TuPe.tls_*`).
- PE: header `ImageBase` trong bộ nhớ giữ giá trị của file (loader Windows ghi đè bằng base thật).
- Mach-O: chỉ 64 bit little-endian. **Không áp dụng rebase/bind** (dyld opcodes, chained fixups; chỉ ghi nhận `has_dyld_info`, `has_chained_fixups`), nên slide khác 0 cho ảnh chưa sửa con trỏ. Không đọc symbol table, export trie, code signature. Ảnh mã hoá bị từ chối map.
- Mach-O: `__PAGEZERO` (prot 0, không có dữ liệu) không được map. `.dylib` liên kết ở địa chỉ 0 nên phải truyền slide >= 0x10000.
- Tên import, dylib, path phải là ASCII in được (path UTF-8 bị từ chối).
- Quota: ảnh <= `TU_MEM_LIMIT` (512 MiB).

## Kiểm thử
`tests/unit/test_pe.tg`, `tests/unit/test_macho.tg`: ảnh tổng hợp, mọi độ dài cắt cụt, từng trường hỏng, mọi byte header với giá trị biên, 4000 ảnh đột biến ngẫu nhiên và 2000 buffer ngẫu nhiên mỗi định dạng.
`test_pe_file.tg`, `test_macho_file.tg`: dump file thật (không tham số thì không làm gì).

```
daomai build tests\unit\test_pe.tg -o work\agents\format\test_pe.exe --path . --release
powershell -ExecutionPolicy Bypass -File work\agents\format\oracle_pe.ps1
powershell -ExecutionPolicy Bypass -File work\agents\format\oracle_macho.ps1
```

### Đã đối chiếu (2026-12-23)
- **PE**, 18 file x86-64 của máy này (16 từ System32, `daomai.exe`, `vcruntime140.dll`), so với loader Windows (`LoadLibraryExW` + `DONT_RESOLVE_DLL_REFERENCES`, `VirtualQuery`) tại cùng base đã rebase, và `objdump -p` (WSL):
  - import thường và relocation khớp hoàn toàn;
  - byte của mọi trang đọc được khớp, trừ các từ loader tự ghi (`ImageBase`, security cookie, con trỏ CFG/XFG/CastGuard/memcpy trong load config);
  - quyền trang khớp, trừ `.didat`: Windows hạ xuống chỉ đọc (bảo vệ delay IAT); ta giữ quyền ghi theo section header.
- **PE, TLS**: 60 DLL System32 có TLS directory khớp directory đã được loader relocate (`work/agents/format/oracle_tls.ps1`); không file nào trong số đó có TLS callback, nên callback mới chỉ có test tổng hợp.
- **PE, chỉ parse**: 1011 file (System32, Python 3.12) không trap; 1006 parse được, 5 bị từ chối vì machine không phải x64/ARM64.
- **Mach-O**: fixture do `llvm-mc` + `ld64.lld` 19 sinh (x86_64, arm64, dylib, fat, chained fixups). Segment, quyền, số section, dylib, dylinker, entry khớp `llvm-otool`; offset/size fat khớp `llvm-otool -f`. LLVM chỉ là oracle: gói Debian giải nén trong `work/agents/format/llvm`, không cài vào hệ thống, không phải dependency.

### Chưa xác minh
- Mach-O chưa thử với binary do Apple toolchain tạo, cũng chưa đối chiếu với loader của macOS (không có máy macOS). Fixture không có `LC_UNIXTHREAD`, fat 64 bit, `LC_REEXPORT_DYLIB`, ảnh mã hoá.
- PE ARM64 chưa thử trên file thật. Delay import chưa đối chiếu với oracle.
