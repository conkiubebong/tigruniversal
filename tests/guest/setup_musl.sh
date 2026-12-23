#!/bin/sh
# Test tooling only: unpack Debian's musl packages into work/musl (nothing is installed system-wide)
# and write a gcc wrapper, work/musl/musl-gcc, that links static musl programs.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
out="$root/work/musl"
mkdir -p "$out/deb" "$out/root"
cd "$out/deb"
apt-get download musl musl-dev musl-tools
for f in *.deb; do dpkg -x "$f" "$out/root"; done
inc="$out/root/usr/include/x86_64-linux-musl"
lib="$out/root/usr/lib/x86_64-linux-musl"
cat > "$out/musl-gcc" <<EOF
#!/bin/sh
# Usage: musl-gcc [gcc flags] file.c -o out   (static only)
gccinc=\$(gcc -print-file-name=include)
exec gcc -static -no-pie -nostdinc -isystem "$inc" -isystem "\$gccinc" -nostdlib "$lib/crt1.o" "$lib/crti.o" "\$@" -L"$lib" -Wl,--start-group -lc -lm -lgcc -Wl,--end-group "$lib/crtn.o"
EOF
chmod +x "$out/musl-gcc"
printf '#include <stdio.h>\nint main(void){printf("musl %%d %%.3f\\n",42,1.5);return 0;}\n' > "$out/hello.c"
"$out/musl-gcc" -O2 "$out/hello.c" -o "$out/hello"
"$out/hello"
