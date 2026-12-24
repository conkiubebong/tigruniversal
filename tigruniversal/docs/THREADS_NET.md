# Threads and sockets: interface contract

Fixed before parallel work. Change it only through the lead.

## Threads
- Guest threads are cooperative: all run on one host thread, preempted by instruction quantum at
  instruction (interpreter) or block (DBT) boundaries. Reason: Tigr exceptions crash across threads
  and reference counts are not atomic (CAPABILITIES.md). No multi-core speedup.
- Opt-in exception, proposed to the lead with the `agent/threads` branch: `run --parallel` runs
  translated code on more host threads that touch no Tigr object ([THREADS.md](THREADS.md)).
- Owner: `tu_linux.tg`, `tu_types.tg` (clone threads, clone3 or ENOSYS, futex, tid, exit vs
  exit_group, signals per thread, scheduler).

## Sockets
- Networking is **off by default**. `tu_net_allow(True)` (CLI `--net`) turns it on; otherwise
  socket() fails with EACCES. The MCP worker never turns it on.
- Host layer `tu_sock.tg` selects `windows/tu_sock_windows.tg` or `linux/tu_sock_linux.tg`. All host
  sockets are non-blocking. Errors are negative **Linux** errno values.
- Guest layer `tu_net.tg`: socket, epoll, select and eventfd system calls.

## Seam between the scheduler and sockets (`tu_net.tg`)
- `TuFile.kind`: `TU_F_SOCK = 7`, `TU_F_EPOLL = 8`, `TU_F_EVENT = 9` (in `tu_vfs_fd.tg`).
- A call that would block returns `TU_DEADLOCK` for a blocking descriptor and `-EAGAIN` otherwise.
  The scheduler retries the same system call later.
- `tu_net_handles(nr) -> bool`, `tu_net_syscall(m, fds, wait, nr, args) -> int`. `wait` is one
  `TuWait` per blocked thread: `deadline` (monotonic ns, 0 = none) is set by `tu_net` for timeouts,
  `done` counts bytes already sent by a blocking send; the scheduler zeroes both when the call ends
  or is interrupted by a signal.
- `tu_net_events(f, events) -> int`: poll bits (IN 1, OUT 4, ERR 8, HUP 16) of any open
  description; `poll` in `tu_linux.tg` uses it for every kind.
- `tu_net_idle(timeout_ms) -> bool`: every thread is blocked; wait for activity on any open socket
  up to the timeout. False when no socket is open (nothing external can wake the guest).
