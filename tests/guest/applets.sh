# BusyBox applets on files, run by `busybox sh` in an empty directory (argument 1).
cd "$1" || exit 9
umask 022
printf 'pear\napple\nfig\napple\n' > fruit
cat fruit
sort fruit | uniq -c
sort -r fruit | head -n 2
tail -n 1 fruit
wc fruit
grep -n apple fruit
sed 's/apple/APPLE/' fruit
awk '{ n[$1]++ } END { for (k in n) print k, n[k] }' fruit | sort
cut -c1-3 fruit
tr a-z A-Z < fruit
mkdir -p d/e
cp fruit d/e/copy
mv d/e/copy d/moved
ls d
ls -1 d/e
find d | sort
cmp fruit d/moved && echo same
md5sum fruit
sha256sum fruit
od -An -c fruit
seq 1 100 | paste -s -d+ - | bc
tar -cf a.tar fruit d
mkdir x && tar -xf a.tar -C x && find x | sort
gzip -c fruit | gunzip -c
dd if=/dev/zero bs=1024 count=3 2>/dev/null | wc -c
echo gone > /dev/null
basename /a/b/c.txt .txt
dirname /a/b/c.txt
expr 6 \* 7
printf '%05d %s\n' 42 x
echo one two three | xargs -n 1 echo item
tee t1 < fruit | wc -l
rm -r d x a.tar t1
ls
test -f fruit && test ! -e d && echo ok
stat -c '%s %F' fruit
cat missing
echo status $?
