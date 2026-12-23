#!/bin/sh
# usage: build.sh name opt...   (run from the project root inside WSL)
set -e
n=$1
for o in "$@"; do
  case $o in -*) work/musl/musl-gcc $o -Wall tests/fp/$n.c -o work/fp/$n$o; ./work/fp/$n$o > work/fp/$n$o.native ;; esac
done