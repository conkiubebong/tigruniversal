# Cây thư mục chuẩn (theo pack-module.ps1, Tigr/docs/modules.md và tigr-anything)

```
TigrUniversal/
├── update.json          # name, imports ["tigruniversal"], verified_targets ["windows-x64"]
├── README.md
├── .gitignore           # work/, planning/, __tgcache__/, *.exe, *.zip
├── tigruniversal/       # thư viện import được (từ src/)
│   ├── __init__.tg      # API public
│   ├── MODULE_MAP.md    # có mục Capabilities
│   ├── LICENSE-MIT, LICENSE-APACHE   # chủ dự án chọn 2026-12-23, như tigr-anything
│   ├── LICENSE-UPSTREAM
│   ├── docs/                 # README.md, đặc tả và ADR
│   └── *.tg             # CPU, bộ nhớ, ELF, ABI Linux, host
├── cli/main.tg          # từ src/tigruniversal.tg
├── mcp/                 # giữ nguyên
├── tests/               # unit, fixtures, guest, fp, probes
├── planning/            # ghi chú công việc, không commit
└── work/                # không commit
```

## Trạng thái
Đã chuyển 2026-12-23. Còn thiếu: phát hành (update.json chưa có version) và `pack-module.ps1 -CheckOnly` (cần git).

## Ràng buộc đã biết
- Tên module trùng giữa các package bị compiler từ chối (E0910): tên file nội bộ phải đủ riêng.
- `pack-module.ps1` đọc file đã commit: cần git mới chạy được `-CheckOnly`.
- Trong README của module, mục Capabilities và ví dụ import chạy được là bắt buộc (MODULE_COMPLETION.md).
