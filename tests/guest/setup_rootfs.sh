#!/bin/sh
# Test tooling only, run in WSL: copy the guest's own dynamic linkers, libraries and BusyBox into
# work/rootfs/{musl,glibc}, which the tests mount as the guest's "/". Symlinks are dereferenced
# because the runtime does not follow links below a mount. Needs work/musl (setup_musl.sh).
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
musl="$root/work/musl/root/usr"
out="$root/work/rootfs"
mkdir -p "$out/deb" "$out/musl/lib" "$out/musl/usr/lib" "$out/glibc/lib64" "$out/glibc/lib/x86_64-linux-gnu" "$out/glibc/usr/lib" "$out/glibc/bin"

cp -L "$musl/lib/x86_64-linux-musl/libc.so" "$out/musl/lib/ld-musl-x86_64.so.1"
cp -L /lib64/ld-linux-x86-64.so.2 "$out/glibc/lib64/"
for lib in libc.so.6 libm.so.6 libresolv.so.2; do
    cp -L "/lib/x86_64-linux-gnu/$lib" "$out/glibc/lib/x86_64-linux-gnu/"
done

cd "$out/deb"
ls busybox-static_*.deb >/dev/null 2>&1 || apt-get download busybox-static
ls busybox_*.deb >/dev/null 2>&1 || apt-get download busybox
for f in busybox*.deb; do
    name=${f%%_*}
    dpkg-deb -x "$f" "$out/deb/$name"
done
cp "$(find "$out/deb/busybox-static" -type f -name busybox | head -n 1)" "$out/busybox-static"
cp "$(find "$out/deb/busybox" -type f -name busybox | head -n 1)" "$out/busybox"
# What "#!/bin/sh" scripts run.
cp "$out/busybox-static" "$out/glibc/bin/sh"

# Dynamic musl: usage musl-gcc-dyn [gcc flags] file.c -o out
inc="$musl/include/x86_64-linux-musl"
lib="$musl/lib/x86_64-linux-musl"
cat > "$out/musl-gcc-dyn" <<EOF
#!/bin/sh
gccinc=\$(gcc -print-file-name=include)
gccdir=\$(dirname "\$(gcc -print-libgcc-file-name)")
case " \$* " in
*" -shared "*) exec gcc -nostdinc -isystem "$inc" -isystem "\$gccinc" -nostdlib "$lib/crti.o" "\$@" -L"$lib" -lc -lgcc "$lib/crtn.o" ;;
*) exec gcc -nostdinc -isystem "$inc" -isystem "\$gccinc" -nostdlib -Wl,--dynamic-linker=/lib/ld-musl-x86_64.so.1 "$lib/Scrt1.o" "$lib/crti.o" "\$gccdir/crtbeginS.o" "\$@" -L"$lib" -lc -lgcc "\$gccdir/crtendS.o" "$lib/crtn.o" ;;
esac
EOF
chmod +x "$out/musl-gcc-dyn"
echo ok
