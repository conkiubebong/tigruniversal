# Windows x64 guests

`tigruniversal run prog.exe [args...]` runs a Windows x64 console program on the interpreter or `dbt`. Guest instructions are emulated; every DLL function is implemented in Tigr (`tu_win*.tg`) from the documented behaviour, and no host DLL is called on the guest's behalf. Linux hosts run it too (exit codes are cut to 8 bits there). macOS hosts have not been tested.

## What is there
- PE32+ loading with relocations, imports by name, static TLS, TEB/PEB through `gs`, the Win64 calling convention, callbacks into the guest.
- A subset of `kernel32.dll` and `msvcrt.dll`: console, command line, environment, exit, heap, `VirtualAlloc`, files, directory search, time, TLS/FLS, critical sections; CRT startup, stdio streams, `printf`, strings, `strto*`, `qsort`, `bsearch`, `atexit`, signals.
- Vectored handlers, the unhandled exception filter and `signal` for faults.
- Files: only drive `C:`, and only what `--mount` / `--mount-rw` list. `--mount-rw /data=DIR` shows `DIR` as `C:\data`. The current directory starts at `C:\`.

`tigruniversal check prog.exe` lists the imports that are not implemented. A program may still run: an unimplemented import ends it only when it is called (functions) or read (variables), with its name and exit 125. Unsupported options, instructions and direct `syscall` also end it with 125. Exit 124 is the instruction limit.

Instructions are those of Linux guests (x86-64-v3 through CPUID); `IsProcessorFeaturePresent` names nothing above SSE2.

`TU_WIN_TRACE=1` in the environment prints each host call.

## Not there
- Threads (`CreateThread`), processes, sockets, registry, GUI.
- Guest DLLs, and any DLL other than the two above. Programs built by MSVC or against the UCRT (`api-ms-win-crt-*`) mostly do not run. Built with MinGW for `msvcrt`, or by the Tigr compiler, is what is tested.
- Table-based SEH: `__try`/`__except` and C++ exceptions.
- `scanf` family and the math functions of `msvcrt` (MinGW's default `__USE_MINGW_ANSI_STDIO` mode brings its own `sscanf` and math).
- `HeapCreate`, overlapped I/O, `SetConsoleMode`, FLS callbacks, `--ffi-manifest`.

## Differences from Windows
File names are case sensitive. Local time is UTC. The ANSI and OEM code pages are UTF-8. `qsort` is stable, so equal elements may come out in another order. A heap block freed twice or never allocated ends the program with `0xC0000374`.

## Tests
`tests\win\run_win.ps1 [-Engine dbt]` (part of `tests\run_all.ps1`): hand assembled PE files, Tigr programs and, with MinGW in WSL, C programs. Where possible the same program also runs natively and stdout, stderr and the exit code must be equal.
