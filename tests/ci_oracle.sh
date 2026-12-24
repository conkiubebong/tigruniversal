#!/usr/bin/env bash
# The Linux half of the guest suites CI runs on Windows, where there is no Linux to compare with:
# build the C guests and keep what they print natively. The PowerShell runners read the directory
# through -Prebuilt. Usage: tests/ci_oracle.sh <dir>
#   MUSL_CC   the static musl compiler (default "musl-gcc -static")
# Needs gcc, a musl compiler, x86_64-w64-mingw32-gcc and a CPU with AVX2, FMA and BMI2.
# The cases and flags are those of tests/simd/run.ps1, tests/run_parallel.ps1 and
# tests/win/run_win.ps1; a case missing here fails in the runner.
set -eu
out=$1
musl=${MUSL_CC:-musl-gcc -static}
mingw=x86_64-w64-mingw32-gcc
mkdir -p "$out/simd" "$out/par" "$out/win"

for flag in avx2 bmi2 fma; do
  grep -qw $flag /proc/cpuinfo || { echo "this CPU has no $flag: it cannot be the oracle"; exit 1; }
done

# The runtime follows Intel; tests/simd/run.ps1 leaves out what differs when this is another vendor.
awk -F': ' '/^vendor_id/ { print $2; exit }' /proc/cpuinfo > "$out/vendor"

simd() { # id source compiler flags...
  local id=$1 src=$2 cc=$3
  shift 3
  $cc "$@" -Wall -Wno-unused-value "tests/simd/$src.c" -o "$out/simd/$id" -lpthread -lm
  "$out/simd/$id" > "$out/simd/$id.native"
  echo "simd $id: $(wc -l < "$out/simd/$id.native") lines"
}
simd sse4-legacy sse4 "$musl" -O2 -msse4.2 -mpopcnt
simd sse4-vex sse4 "$musl" -O2 -mavx2
simd avx avx "$musl" -O2 -mavx2
simd fma fma "$musl" -O2 -mavx2 -mfma -mf16c
simd bmi bmi "$musl" -O2 -march=x86-64-v3
simd state state "$musl" -O2 -march=x86-64-v3
simd vexmap vexmap "$musl" -O1 -mavx2
simd libc libc "gcc -static" -O3 -march=x86-64-v3

build_par() { # source flags...
  local src=$1
  shift
  $musl -O2 -Wall -Wno-unused-function "$@" "tests/guest/par/$src.c" -o "$out/par/$src.elf"
}
for src in atomics order maps process sync compute ending; do build_par $src; done
build_par avx -march=x86-64-v3

record() { # id source args...
  local id=$1 src=$2 code=0
  shift 2
  (ulimit -c 0; timeout -s KILL 300 "$out/par/$src.elf" "$@" < /dev/null) > "$out/par/$id.out" 2> /dev/null || code=$?
  echo "$code" > "$out/par/$id.exit"
  if [ "$code" = 99 ] || [ "$code" = 137 ] || grep -q '^FAIL ' "$out/par/$id.out"; then
    echo "par $id fails natively (exit $code)"
    cat "$out/par/$id.out"
    exit 1
  fi
  echo "par $id: exit $code"
}
for id in atomics order maps process sync avx; do record $id $id; done
record compute compute 8 16
for how in exit abort segv exec; do record ending-$how ending $how; done

for n in api crash fmt escape cruntime; do $mingw -O2 tests/win/$n.c -o "$out/win/$n.exe" -lm; done
$mingw -O2 -D__USE_MINGW_ANSI_STDIO=0 tests/win/fmt.c -o "$out/win/fmtms.exe" -lm
echo "windows: $(ls "$out/win" | wc -l) programs"
