#!/bin/sh
# Boot the kernel once per case and check console output (stdout and stderr share it), exit status
# and ENOSYS traces. Logs: build/smoke/<case>.log; summary: build/smoke/summary.txt.
# A case is: name, expected status, extended regex every one of whose `~`-separated parts must match, command.
set -u
. "$(dirname "$0")/env.sh"
O=$R/build/smoke; mkdir -p "$O"; : > "$O/summary.txt"

boot() { # name command...
	name=$1; shift
	"$R/scripts/run.sh" "$@" > "$O/$name.log" 2>&1 < /dev/null
	echo $? > "$O/$name.status"
}
check() { # name status regexes
	got=$(cat "$O/$1.status"); why=
	[ "$got" = "$2" ] || why=" status $got, expected $2;"
	tr -d '\r' < "$O/$1.log" > "$O/$1.txt"
	rest=$3
	while [ -n "$rest" ]; do
		re=${rest%%~*}; [ "$re" = "$rest" ] && rest= || rest=${rest#*~}
		grep -Eq -- "$re" "$O/$1.txt" || why="$why missing /$re/;"
	done
	traces=$(sed -n 's/.*ENOSYS \([0-9]*\).*/\1/p' "$O/$1.txt" | sort -n | uniq -c | awk '{printf "%s%s x%s", s, $2, $1; s=", "}')
	if [ -n "$why" ]; then echo "FAIL $1:$why" ; else echo "ok   $1 (status $got; ENOSYS: ${traces:-none})"; fi | tee -a "$O/summary.txt"
	[ -z "$why" ]
}

RC='FreeBSD.*amd64~^uname$~^redirected$~^again$~^cwd /etc$~^loop 3$~^nologin status 1$~^subshell status 3$~caught USR1~^background$~^waited 0$~nosuch: not found~^missing status 127$~, 0 failed~^abi status 0$~init: status 1280'
# At most 4 machines at a time.
boot echo /bin/echo hello freebsd &
boot nologin /usr/sbin/nologin &
boot ls /bin/ls -la / &
boot cat /bin/cat /etc/motd &
wait
boot uname /bin/uname -srm &
boot pwd /bin/pwd &
boot false /bin/sh -c false &
boot missing /bin/nosuch &
wait
boot sh &
CPU=max boot sh-cpumax &
MEM=32 boot sh-32m &
MEM=1024 boot sh-1g &
wait
MEM=2048 boot ram-2g /bin/echo hi &
wait

bad=0
check echo 0 '^hello freebsd$~init: status 0' || bad=1
check nologin 1 'This account is currently not available' || bad=1
check ls 0 ' bin$~ dev$~ etc$~ tmp$' || bad=1
check cat 0 "$(head -n 1 "$R/rootfs/etc/motd" | sed 's/[][\.*^$+?(){}|]/\\&/g')" || bad=1
check uname 0 '^FreeBSD 15.0-RELEASE amd64$' || bad=1
check pwd 0 '^/$' || bad=1
check false 1 'init: status 256' || bad=1
check missing 98 '^boot: error 2$' || bad=1
for n in sh sh-cpumax sh-32m sh-1g; do check $n 5 "$RC" || bad=1; done
check ram-2g 98 '^boot: error 27$' || bad=1
exit $bad
