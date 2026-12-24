# macOS x86-64 guests

`tigruniversal run prog` runs simple command line Mach-O programs on a Windows or Linux host, with the interpreter or
`--engine dbt`. `check` loads without running. Exit codes are those of the Linux guest (125 refused, 124 instruction
limit, 139/132/136 faults, 134 `abort`, 141 broken pipe, 140 an unsupported Mach trap).

## What loads
- x86-64 `MH_EXECUTE`, thin or a slice of a universal file. ARM64, 32 bit, dylibs and bundles are refused.
- Static programs (`LC_UNIXTHREAD`) with the kernel's initial stack, and dynamic ones (`/usr/lib/dyld`, `LC_MAIN` or
  `LC_UNIXTHREAD`) with argc, argv, envp and apple (`executable_path=` only).
- dyld work: bind and lazy bind opcodes (all bound at load), and chained fixups with 64 bit pointer formats 2 and 6.
  The image is loaded at its own addresses (no ASLR).
- The only library is libSystem, replaced by the shim below. Weak imports and weak libraries that are missing are 0.
- Refused with a message: other libraries, any function the shim lacks (all are listed), module initializers and
  terminators, thread local variables, classic relocations, encrypted images, unknown required load commands.

## libSystem shim
`tu_darwin_shim.tg`, written for this runtime; nothing of Apple's libSystem is used.
- Files: `open openat close read write pread pwrite readv writev lseek dup dup2 fcntl ioctl fsync stat fstat lstat
  fstatat` (the `$INODE64` symbols), `access unlink unlinkat mkdir mkdirat rmdir rename truncate ftruncate chdir
  fchdir getcwd` (not with NULL), `umask isatty`.
- Memory: `mmap munmap mprotect madvise memcpy memmove memset bzero memcmp strlen`.
- Process and time: `_exit exit abort __error getpid getppid getuid geteuid getgid getegid nanosleep clock_gettime
  gettimeofday getentropy arc4random_buf`, `__stack_chk_guard`, `__stack_chk_fail`.

There is no stdio (`printf`, `puts`), allocator (`malloc`), signals, threads, processes, sockets or directory listing,
so C programs that use them are refused. Programs built by DaoMai for `--target macos-x64` import only `read write
open close lseek mmap munmap _exit __error` plus their own `@extern` functions.

## System calls
`tu_darwin_sys.tg`: the BSD calls (class 2, carry flag and errno on failure) behind the functions above, and
`thread_fast_set_cthread_self`. Files go through the same VFS as Linux guests (nothing is visible unless mounted; the
working directory starts at `/`), with Darwin flags, errno values and 64-bit inode `struct stat`. Other BSD calls fail
with ENOSYS and a diagnostic naming them; Mach traps end the program.

## Tests
- `tests/unit/test_darwin.tg`: hand-made Mach-O programs (static, bind opcodes, chained fixups), refusals and 3000
  mutated images.
- `tests/run_macho.ps1 [-Linux]`: `tests/macho/*.tg` built for macos-x64, compared with native Windows builds where
  possible; `-Linux` repeats them with a linux-x64 build of the runtime in WSL.

## Not verified
No macOS machine or Apple toolchain was available: nothing built by Xcode or clang has been run, and the chained fixups
were only tested with hand-made images. Behaviour was not compared with a real macOS kernel.
