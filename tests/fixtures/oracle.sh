#!/bin/sh
# Run one fixture natively (oracle only). Usage: oracle.sh <elf> [args...]
# Prints one line: <exit code> <stdout length> <stdout sha256> <stdout base64, first 4096 bytes>
d=$(mktemp -d) || exit 1
cp "$1" "$d/fixture" || exit 1
chmod +x "$d/fixture"
shift
cd "$d" || exit 1
timeout 5 ./fixture "$@" >out 2>err </dev/null
code=$?
len=$(wc -c <out)
sum=$(sha256sum out | cut -d' ' -f1)
b64=$(head -c 4096 out | base64 -w0)
echo "$code $len $sum $b64"
cd / && rm -rf "$d"
