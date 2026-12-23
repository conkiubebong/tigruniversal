# Agent execution contract
Inspect actual Tigr compiler, standard library and tigr-anything module conventions first. Record capabilities and missing primitives; never invent syntax or APIs. All production code and MCP server must be Tigr; OS FFI is allowed. No LLVM, QEMU, Wine or foreign-language runtime dependency. External tools may serve as test oracles only. Respect upstream licenses; independently implement interfaces.

## Work allocation
| Wave | Agent | Effort | Deliverable |
|---|---|---|---|
| 0 | Lead | High | Compiler capability probes, ADRs, interfaces |
| 1 | Binary | Medium | ELF parser, mapping, relocations |
| 1 | CPU | High | x64 decoder, interpreter, precise exceptions |
| 1 | Host | High | Windows memory, file, thread, socket backend |
| 1 | QA | Medium | Fixtures, oracle runner, MCP transport |
| 2 | ABI | High | Linux process model, syscall dispatcher, VFS |
| 2 | JIT | High | Verified IR, code cache, x64 backend |
| 3 | FFI | High | Typed cross-ABI calls, callbacks, TLS |
| 4 | Platform | High | macOS/Linux hosts, ARM64, Android |
| 5 | Format | High | PE/Win32 and Mach-O/Darwin guest support |

Use separate worktrees, small commits, interface contracts before parallel work. Low-cost agents handle docs and fixture generation; high reasoning for CPU, ABI and memory correctness. Lead integrates only green changes. No claims of compatibility without actual tests. Fix compiler defects upstream with minimal repros, not application workarounds. Publish reusable modules separately after API stabilization; avoid duplicate modules already in tigr-anything.
