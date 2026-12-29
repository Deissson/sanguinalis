#!/bin/sh
# Boot both kernels once per case and check console output (stdout and stderr share it), exit status and
# ENOSYS traces. Logs: build/smoke/<variant>-<case>.log; summary: build/smoke/summary.txt.
# Usage: smoke.sh [case-name-pattern]. Build everything first with scripts/all.sh.
set -u
. "$(dirname "$0")/env.sh"
O=$R/build/smoke; mkdir -p "$O"; : >"$O/summary.txt"
only=${1:-}; jobs=0; list=

# case VARIANT NAME STATUS REGEXES COMMAND...   every one of the `~`-separated regexes must match a line
case_() {
	v=$1 name=$1-$2 want=$3 res=$4; shift 4
	case $name in *$only*) ;; *) return ;; esac
	list="$list $name"
	(
		SANGUINALIS_COMPAT_FREEBSD=$([ "$v" = freebsd ] && echo 1 || echo 0) "$R/scripts/run.sh" "$@" >"$O/$name.log" 2>&1 </dev/null
		got=$?; why=
		[ $got = "$want" ] || why=" status $got, expected $want;"
		tr -d '\r' <"$O/$name.log" >"$O/$name.txt"
		while [ -n "$res" ]; do
			re=${res%%~*}; [ "$re" = "$res" ] && res= || res=${res#*~}
			[ ${#why} -gt 120 ] || grep -Eq -- "$re" "$O/$name.txt" || why="$why missing /$re/;"
		done
		traces=$(sed -n 's/.*ENOSYS \([0-9]*\).*/\1/p' "$O/$name.txt" | sort -n | uniq -c | awk '{printf "%s%s x%s", s, $2, $1; s=", "}')
		[ -z "$why" ] && echo "ok   $name (status $got; ENOSYS: ${traces:-none})" >"$O/$name.res" || echo "FAIL $name:$why" >"$O/$name.res"
	) &
	jobs=$((jobs + 1)); [ $((jobs % 4)) -ne 0 ] || wait # four machines at a time
}

NRC='^rc: pid 1 on Sanguinalis$~^Sanguinalis 0.3~^d +0 etc$~^redirected$~^again$~^/etc$~^false status 1$~^and-or ok$~^var value$~^child status 3$~^background$~^waited 0$~^missing status 127$~^sh: nosuch: not found$~^cat: /nope: not found$~, 0 failed~^abi status 0$~init: status 1280'
FRC='FreeBSD.*amd64~^uname$~^redirected$~^again$~^cwd /etc$~^loop 3$~^nologin status 1$~^subshell status 3$~caught USR1~^background$~^waited 0$~nosuch: not found~^missing status 127$~, 0 failed~^abi status 0$~init: status 1280'
F=/compat/freebsd
STRESS='^hog: slept [0-9]+ ms$~^stress: ok$~init: status 0'
case_ native stress 0 "$STRESS" /bin/stress
case_ native echo 0 '^hello native$~init: status 0' /bin/echo hello native
case_ native missing 98 '^boot: error 2$' /bin/nosuch
case_ native sh 5 "$NRC" /bin/sh /etc/rc
CPU=max case_ native sh-cpumax 5 "$NRC" /bin/sh /etc/rc
MEM=32 case_ native sh-32m 5 "$NRC" /bin/sh /etc/rc
MEM=16384 case_ native stress-16g 0 "$STRESS" /bin/stress
UEFI=1 MEM=512 CPU=max case_ native uefi-stress 0 "$STRESS" /bin/stress
UEFI=1 MEM=6144 case_ native uefi-6g 0 "$STRESS" /bin/stress
UEFI=1 MEM=16384 CPU=max case_ freebsd uefi-16g 0 '^dyn: 29 checks, 0 failed$~init: status 0' $F/static/dyn
case_ freebsd echo 0 '^hello freebsd$~init: status 0' $F/static/echo hello freebsd
case_ freebsd nologin 1 'This account is currently not available' $F/usr/sbin/nologin
case_ freebsd ls 0 ' bin$~ dev$~ etc$~ tmp$' $F/static/ls -la /
case_ freebsd pipeline 0 '^hello$~^bin.*etc.*tmp~^status 3$~^missing 127$~init: status 0' $F/static/sh /etc/rc.pipe
case_ freebsd dyn-env 0 'init: status 0' $F/usr/bin/env
case_ freebsd dyn-ls 0 ' bin$~ dev$~ etc$~ tmp$~init: status 0' $F/bin/ls -la /
case_ freebsd dyn-sh 5 '^/etc$~^dyn 42$~^PWD=/etc$~init: status 1280' $F/bin/sh /etc/rc.dyn
case_ freebsd dyn 0 '^dyn: 29 checks, 0 failed$~init: status 0' $F/static/dyn
case_ freebsd threads 0 '^thr: 446 checks, 0 failed$~init: status 0' $F/static/thr
case_ freebsd native 5 "$NRC" /bin/sh /etc/rc
case_ freebsd sh 5 "$FRC" $F/static/sh /etc/rc.freebsd
CPU=max case_ freebsd sh-cpumax 5 "$FRC" $F/static/sh /etc/rc.freebsd
MEM=32 case_ freebsd sh-32m 5 "$FRC" $F/static/sh /etc/rc.freebsd
MEM=1024 case_ freebsd sh-1g 5 "$FRC" $F/static/sh /etc/rc.freebsd
wait
# whole-machine tests with their own scripts, side by side
more=
extra() { case ${only:-$1} in "$1") more="$more $O/$1.sum"; shift; "$@" >"${more##* }" 2>&1 & ;; esac; }
extra audio python3 "$R/scripts/audio_test.py" # by itself: QEMU loses samples on a busy host
wait
extra disk "$R/scripts/disk_test.sh"
extra input python3 "$R/scripts/input_test.py"
extra usb "$R/scripts/usb_test.sh"
extra gui python3 "$R/scripts/gui_test.py"
extra drm python3 "$R/scripts/drm_test.py"
extra net python3 "$R/scripts/net_test.py"
wait
{ for n in $list; do cat "$O/$n.res"; done; [ -z "$more" ] || cat $more; } | tee "$O/summary.txt"
! grep -q ^FAIL "$O/summary.txt"
