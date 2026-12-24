# Cross test matrix

`.github/workflows/matrix.yml`, run 51597151645 (2026-12-24), DaoMai 0.2.39. All hosts get the
same builds, cross-compiled on Windows. Guest programs are static C programs built with musl and
with glibc on ubuntu-24.04; their stdout and exit status are compared with what they print there
natively (`tests/run_cross_guests.sh`).

| Host | Unit tests | musl guests | glibc guests |
|---|---|---|---|
| Windows x64, interp | 25/25, one skipped | 39/39 | 39/39 |
| Windows x64, dbt | | 39/39 | 39/39 |
| Linux x64, interp (debug build) | 17/17 | 39/39 | 39/39 |
| Android ARM64, interp (Bionic container) | 17/17 | 39/39 | 39/39 |
| macOS Intel, interp | 17/17 | 38/39 | 38/39 |
| macOS Apple Silicon (Rosetta 2), interp | 17/17 | 35/39 | 35/39 |
| macOS 26 Apple Silicon, native, interp | 17/17 | 38/39 | 38/39 |

The 24 fixtures also run on every host; a failure there fails the job.

The `guests-windows` job (run 51622812137, Windows x64 on an AMD CPU, native output recorded on an
Intel CPU):

| Suite | Passed |
|---|---|
| Windows guests, interp and dbt | 40/40 each |
| macOS x86-64 guests | 18/18 |
| x86-64-v3 guests, interp and dbt | 7/7 each, `vexmap` not compared ([TESTING.md](TESTING.md#ci-matrix)) |
| `--parallel` | 11/11 |
The Android row runs on ARM64 hardware in the `termux/termux-docker` image (Android 9, API 28),
not on a device.
The skipped unit test is `test_soft_x87`: that runner had an AMD CPU, x87 results differ between
vendors, and the software x87 follows Intel. It passes on an Intel Xeon E5-2686 v4.

The native Apple Silicon build runs on `macos-26` only; other macOS versions were not tried. The
`soft_*` tests compare with x86 hardware and do not run there.

## Known differences

- macOS (all three), `net-refused`: a connect to a bound, not listening port times out instead of being refused.
- Rosetta 2, `fp-libc`, `fp-sse`, `fp-x87`: NaN results of `remainder`, some `cmpps`/`cmpss`
  results and x87 arithmetic differ. The same programs match on Intel Macs; the cause inside
  Rosetta was not investigated.

## Not compared

Results that differ between x86 CPU models, because the oracle ran on another machine: `rcpps`,
`rsqrtps`, x87 transcendentals, the FXSAVE image and the long double column of `fp-libc`. On one
CPU (Windows runtime against WSL2) these three programs matched native bit for bit. The software
floating point of macos-arm64 does not: on those lines it differs where [PORTING.md](PORTING.md)
says it approximates.

Left out of the guest set: programs needing mounts, a dynamic loader or BusyBox.
