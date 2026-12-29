#!/bin/sh
# Persistence over every block driver: write files, power off, check the file system from the host, boot again and
# compare. The usb case boots from the image itself through OVMF. Usage: disk_test.sh [virtio|nvme|usb]...
set -u
. "$(dirname "$0")/env.sh"
O=$R/build/disk; mkdir -p "$O"
PATH=$PATH:/sbin:/usr/sbin
[ $# -gt 0 ] || set -- virtio nvme usb
die() { echo "FAIL disk-$t: $1"; exit 1; }
has() { tr -d '\r' <"$O/$t.log" | grep -Eq -- "$1" || die "$n: missing /$1/"; }
boot() { # boot number, script, exit status QEMU leaves behind
	n=$1
	case $t in
	usb) USB=$O/$t.img LIMIT=60 "$R/scripts/run.sh" ;;
	nvme) QEMU_ARGS="-drive if=none,id=d,format=raw,file=$O/$t.img -device nvme,serial=1,drive=d" "$R/scripts/run.sh" /bin/sh "$2" ;;
	*) QEMU_ARGS="-drive if=none,id=d,format=raw,file=$O/$t.img -device virtio-blk-pci,drive=d" "$R/scripts/run.sh" /bin/sh "$2" ;;
	esac >"$O/$t.log" 2>&1 </dev/null
	rc=$?; cp "$O/$t.log" "$O/$t-$n.log"
	[ $rc = 0 ] || die "boot $n: status $rc"
	# the data partition, checked by e2fsck
	start=$(LD_LIBRARY_PATH=$T/tools3/usr/lib/x86_64-linux-gnu "$T/tools3/usr/sbin/sfdisk" -l -o Start,Name "$O/$t.img" | awk '/sanguinalis-data/{print $1}')
	dd if="$O/$t.img" of="$O/$t.data" bs=512 skip="$start" conv=sparse status=none
	truncate -s 16M "$O/$t.data"
	e2fsck -fn "$O/$t.data" >"$O/$t-$n.fsck" 2>&1 || die "boot $n: e2fsck: $(sed -n 3,5p "$O/$t-$n.fsck" | tr '\n' ' ')"
	dumpe2fs -h "$O/$t.data" 2>/dev/null | grep -q 'state: *clean' || die "boot $n: not marked clean"
}
for t; do
	(
		rm -f "$O/$t.img"
		"$R/scripts/usbimg.sh" "$O/$t.img" 16 /bin/sh /etc/rc.disk1 >/dev/null || die image
		boot 1 /etc/rc.disk1
		has '/data mounted'; has '^wrote$'; has '^power off$'
		debugfs -R "dump /dir/prog $O/$t.prog" "$O/$t.data" 2>/dev/null
		cmp -s "$O/$t.prog" "$R/build/user/stress" || die "host reads other bytes"
		[ "$(debugfs -R 'cat /dir/note' "$O/$t.data" 2>/dev/null)" = "remember this" ] || die "host reads another note"
		if [ $t = usb ]; then # same disk, other command line
			export LD_LIBRARY_PATH="$T/tools3/usr/lib/x86_64-linux-gnu" MTOOLS_SKIP_CHECK=1
			mc() { "$T/tools3/usr/bin/mcopy" -o -i "$O/$t.img@@1M" "$@"; }
			mc ::/boot/limine.conf - | sed 's/rc.disk1/rc.disk2/' >"$O/limine.conf" && mc "$O/limine.conf" ::/boot/limine.conf
			unset LD_LIBRARY_PATH
		fi
		boot 2 /etc/rc.disk2
		has '^remember this$'; has '^same bytes$'; has '^cmp works$'; has '^ran from disk$'; has '^not empty$'; has '^removed$'; has '^rebooting$'
		[ "$(debugfs -R 'cat /log' "$O/$t.data" 2>/dev/null)" = second ] || die "log"
		echo "ok   disk-$t"
	) >"$O/$t.res" 2>&1 &
done
wait
rc=0; for t; do cat "$O/$t.res"; grep -q ^ok "$O/$t.res" || rc=1; done; exit $rc
