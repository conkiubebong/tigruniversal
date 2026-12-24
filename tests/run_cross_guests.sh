#!/usr/bin/env bash
# Cross-host differential test. `record` (Linux x64) builds the guest C programs statically with
# musl and with glibc and keeps what they print natively; `check` runs them under a runtime on
# any host and compares stdout and exit status.
#   tests/run_cross_guests.sh record <dir>
#   tests/run_cross_guests.sh check <dir> <runtime> <engine> <result-file>
# Left out: programs that need mounts, a dynamic loader, BusyBox, or have no native oracle.
# Not compared: results the CPU itself may round differently from one model to another (reciprocal
# estimates, x87 transcendentals and the FXSAVE image after them), because the program was
# recorded on another machine. On one CPU they match native bit for bit.
set -u
mode=$1
dir=$2
# Seconds allowed for one program; a host that emulates floating point in software needs more.
limit() { perl -e 'alarm shift; exec @ARGV' "${GUEST_LIMIT:-120}" "$@"; }

if [ "$mode" = record ]; then
  for libc in musl glibc; do
    cc=musl-gcc
    [ "$libc" = glibc ] && cc=gcc
    mkdir -p "$dir/$libc"
    for src in tests/guest/*.c tests/guest/threads/*.c tests/guest/net/*.c tests/fp/*.c; do
      case "$src" in
        */dyn.c | */libdyn.c | */vfs.c | */escape.c | */proc.c | */sieve.c | */denied.c | */nc.c) continue ;;
      esac
      name=$(basename "$(dirname "$src")")-$(basename "$src" .c)
      $cc -static -O2 -pthread -w -I "$(dirname "$src")" -o "$dir/$libc/$name" "$src" -lm ||
        { echo "BUILD FAIL $libc $src"; exit 1; }
    done
    (
      cd "$dir/$libc" || exit 1
      for name in *; do
        case "$name" in *.out | *.exit) continue ;; esac
        limit env -i "./$name" < /dev/null > "$name.out" 2> /dev/null
        echo $? > "$name.exit"
      done
    )
    echo "$libc: recorded $(ls "$dir/$libc"/*.exit | wc -l) programs"
  done
  exit 0
fi

cpu_filter() {
  case "$1" in
    fp-sse) sed -E '/^(rsqrtps|rsqrtss|rcpps|rcpss) /d' ;;
    fp-x87) sed -E '/^(depth )?(f2xm1|fyl2x|fyl2xp1|fptan|fpatan|fsincos|fsin|fcos) |^fxsave/d' ;;
    # The last column of a result line is the long double (x87) value.
    fp-libc) sed -E '/ -> /s/ -?0x[0-9a-f.]+p[+-]?[0-9]+$//' ;;
    *) cat ;;
  esac
}

# Differences of the host itself, reported but not counted as a failed run.
# macOS lets a connect to a bound, not listening port time out instead of refusing it.
known=""
[ "$(uname -s)" = Darwin ] && known=" net-refused "
# On Apple Silicon the guest's floating point runs through Rosetta 2, which does not reproduce
# x86 results bit for bit (NaN payloads, some compare predicates, x87 arithmetic).
if [ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] && file "$3" | grep -q x86_64; then
  known="$known fp-libc fp-sse fp-x87 "
fi

runtime=$(cd "$(dirname "$3")" && pwd)/$(basename "$3")
engine=$4
result=$(cd "$(dirname "$5")" && pwd)/$(basename "$5")
status=0
for libc in musl glibc; do
  total=0
  passed=0
  bad=""
  cd "$dir/$libc" || exit 1
  for expected in *.exit; do
    name=${expected%.exit}
    total=$((total + 1))
    limit "$runtime" run --engine "$engine" --net "./$name" < /dev/null > "$name.got" 2> "$name.err"
    code=$?
    cpu_filter "$name" < "$name.out" > "$name.want"
    cpu_filter "$name" < "$name.got" > "$name.have"
    if [ "$code" = "$(cat "$expected")" ] && cmp -s "$name.have" "$name.want"; then
      passed=$((passed + 1))
    else
      bad="$bad $name"
      case "$known" in
        *" $name "*) echo "KNOWN $libc $engine $name (exit $code, native $(cat "$expected"))" ;;
        *) status=1; echo "FAIL $libc $engine $name (exit $code, native $(cat "$expected"))" ;;
      esac
      diff "$name.want" "$name.have" | head -n 6
      tail -n 4 "$name.err"
    fi
  done
  cd - > /dev/null || exit 1
  echo "guests $libc $engine: $passed of $total match native Linux"
  echo "$libc|$engine|$passed/$total|$bad" >> "$result"
done
exit $status
