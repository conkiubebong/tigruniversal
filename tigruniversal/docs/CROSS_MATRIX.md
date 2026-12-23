# Cross test matrix

`.github/workflows/matrix.yml`, run 51393801919 (2026-12-23), DaoMai 0.2.37. All hosts get the
same builds, cross-compiled on Windows. Guest programs are static C programs built with musl and
with glibc on ubuntu-24.04; their stdout and exit status are compared with what they print there
natively (`tests/run_cross_guests.sh`).

| Host | Unit tests | musl guests | glibc guests |
|---|---|---|---|
| Windows x64, interp | 23/23, one skipped | 39/39 | 39/39 |
| Windows x64, dbt | | 39/39 | 39/39 |
| Linux x64, interp (debug build) | 15/15 | 39/39 | 39/39 |
| macOS Intel, interp | 15/15 | 38/39 | 38/39 |
| macOS Apple Silicon (Rosetta 2), interp | 15/15 | 35/39 | 35/39 |

The 24 fixtures also run on every host; a failure there fails the job.

The skipped unit test is `test_soft_x87`: that runner had an AMD CPU, x87 results differ between
vendors, and the software x87 follows Intel. It passes on an Intel Xeon E5-2686 v4.

## macOS Apple Silicon, native

`macos-arm64` is not in `matrix.yml`: it needs a DaoMai that is not released ([PORTING.md](PORTING.md)).
It was built on a developer machine and run once on a GitHub `macos-26-arm64` runner, run
51386661686 (2026-12-23). Other macOS versions were not tried.

| Host | Unit tests | Fixtures | musl guests | glibc guests |
|---|---|---|---|---|
| macOS 26 arm64, interp | 15/15 | 24/24 | 38/39 | 38/39 |

The failing program is `net-refused`. The `soft_*` tests compare with x86 hardware and do not run
there.

## Known differences

- macOS, `net-refused`: a connect to a bound, not listening port times out instead of being refused.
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
