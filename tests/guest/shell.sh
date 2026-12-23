# Shell features that need fork, execve, pipes, wait and signals; argument 1 is an empty directory.
cd "$1" || exit 9
echo a b c | wc -w
x=$(seq 5 | tail -n 1); echo "sub $x $(echo $(echo nested))"
for i in 1 2 3; do (exit $i); echo "code $?"; done
( cd /; pwd ); pwd
f() { local n=$1; [ "$n" -le 1 ] && echo 1 && return; echo $((n * $(f $((n - 1))))); }
f 6
yes | head -n 3
seq 200000 | wc -c
seq 3 | while read n; do echo "read $n"; done
sleep 0.2 & p=$!; echo started; wait $p; echo "waited $?"
(sleep 0.2; echo late) & echo early; wait
false & wait $!; echo "bg status $?"
sleep 5 & k=$!; kill $k; wait $k; echo "killed $?"
trap 'echo got USR1' USR1; kill -USR1 $$; echo after
trap 'echo bye' EXIT
sh -c 'echo inner $0 $1; exit 4' name arg; echo "inner status $?"
printf '#!/bin/sh\necho script $1\nexit 6\n' > s.sh
chmod +x s.sh
./s.sh param; echo "script status $?"
exec 3> log; echo to-log >&3; exec 3>&-; cat log
echo both 2>&1 >out; cat out
cat <<EOF
here $((2 + 3))
EOF
printf 'k=v\n' | { IFS== read a b; echo "$b $a"; }
echo start | tr a-z A-Z | rev | rev
exec 2>&1
nosuchcommand 2>/dev/null; echo "missing $?"
env -i Z=1 env
echo end
