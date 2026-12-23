#!/usr/bin/env bash
# Differential guest programs for the macOS host. `record` (Linux x64) builds them statically
# with musl and keeps what they print natively; `check <runtime>` (macOS) compares.
#   tests/run_mac_guests.sh record out/guests
#   tests/run_mac_guests.sh check out/guests out/tigruniversal
# Left out: programs that need mounts, a dynamic loader, BusyBox, or have no native oracle.
set -u
mode=$1
dir=$2
limit() { perl -e 'alarm 120; exec @ARGV' "$@"; }

if [ "$mode" = record ]; then
  mkdir -p "$dir"
  for src in tests/guest/*.c tests/guest/threads/*.c tests/guest/net/*.c tests/fp/*.c; do
    case "$src" in
      */dyn.c | */libdyn.c | */vfs.c | */escape.c | */proc.c | */sieve.c | */denied.c | */nc.c) continue ;;
    esac
    name=$(basename "$(dirname "$src")")-$(basename "$src" .c)
    musl-gcc -static -O2 -pthread -I "$(dirname "$src")" -o "$dir/$name" "$src" -lm ||
      { echo "BUILD FAIL $src"; exit 1; }
  done
  cd "$dir"
  for name in *; do
    case "$name" in *.out | *.exit) continue ;; esac
    limit env -i "./$name" < /dev/null > "$name.out" 2> /dev/null
    echo $? > "$name.exit"
    echo "$name: exit $(cat "$name.exit"), $(wc -c < "$name.out") bytes"
  done
  exit 0
fi

runtime=$(cd "$(dirname "$3")" && pwd)/$(basename "$3")
cd "$dir"
total=0
failed=0
for expected in *.exit; do
  name=${expected%.exit}
  total=$((total + 1))
  limit "$runtime" run --net "./$name" < /dev/null > "$name.got" 2> "$name.err"
  code=$?
  if [ "$code" = "$(cat "$expected")" ] && cmp -s "$name.got" "$name.out"; then
    echo "ok   $name"
  else
    failed=$((failed + 1))
    echo "FAIL $name (exit $code, native $(cat "$expected"))"
    diff "$name.out" "$name.got" | head -n 8
    tail -n 5 "$name.err"
  fi
done
echo "mac guests: $((total - failed)) of $total match native Linux"
[ "$failed" = 0 ]
