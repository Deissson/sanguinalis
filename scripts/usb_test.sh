#!/bin/sh
# Test build_and_install_usb.sh: what it refuses, and that a write arrives. lsblk, dd, umount, blockdev, cmp and sudo
# are replaced by stand-ins that know a few imaginary disks and write to files here, so no real disk is ever opened.
set -u
. "$(dirname "$0")/env.sh"
O=$R/build/usbtest; rm -rf "$O"; mkdir -p "$O/bin" "$O/dev"
cp -r --sparse=always "$R/scripts" "$O/scripts" # a copy, so the image goes to build/usbtest/build
mkdir -p "$O/build"; ln -s "$R/.toolchain" "$O/.toolchain"
for v in native freebsd; do mkdir -p "$O/build/$v"; ln -s "$R/build/$v/kernel.elf" "$R/build/$v/ramfs.img" "$O/build/$v/"; done
cat >"$O/bin/lsblk" <<'S'
#!/bin/sh
# name type rm tran ro size mountpoint-of-partition-1
echo "lsblk $*" >>"$STATE/calls"
for dev; do :; done
case $dev in
/dev/fakeusb) set -- disk 1 usb 0 8000000000 "/media/me/old stick" ;; /dev/fakessd) set -- disk 0 usb 0 8000000000 '' ;;
/dev/fakeroot) set -- disk 1 usb 0 8000000000 / ;; /dev/fakeswap) set -- disk 0 nvme 0 8000000000 '[SWAP]' ;;
/dev/fakefixed) set -- disk 0 sata 0 8000000000 '' ;; /dev/fakeluks) set -- disk 1 usb 0 8000000000 '' crypt ;;
/dev/faketiny) set -- disk 1 usb 0 1000000 '' ;; /dev/fakero) set -- disk 1 usb 1 8000000000 '' ;;
/dev/fakeusb1) set -- part 1 usb 0 8000000000 '' ;; *) echo "lsblk: $dev: not a block device" >&2; exit 32 ;;
esac
args=$(tail -1 "$STATE/calls")
case $args in
*"-bdno TYPE "*) echo "$1" ;; *"-bdno RM "*) echo "$2" ;; *"-bdno TRAN "*) echo "$3" ;; *"-bdno RO "*) echo "$4" ;; *"-bdno SIZE "*) echo "$5" ;;
*"-bdno SIZE,MODEL,SERIAL "*) echo "$5 Stick $([ -e "$STATE/swapped" ] && [ "$(grep -c SERIAL "$STATE/calls")" -gt 1 ] && echo 2 || echo 1)" ;;
*"-nro TYPE,MOUNTPOINT "*) echo "disk "; echo "part $6"; [ $# -lt 7 ] || echo "$7 " ;;
*"-nrpo NAME,MOUNTPOINT "*) echo "$dev "; echo "${dev}1 $6" ;;
*) echo "NAME SIZE ($dev)" ;;
esac
S
cat >"$O/bin/dd" <<'S'
#!/bin/sh
case "$*" in *of=/dev/*) echo "dd $*" >>"$STATE/calls"; exec /bin/dd "$(echo "$1")" of="$STATE/written" bs=4M status=none ;; esac
exec /bin/dd "$@"
S
printf '#!/bin/sh\necho "umount $*" >>"$STATE/calls"\n' >"$O/bin/umount"
printf '#!/bin/sh\necho "blockdev $*" >>"$STATE/calls"\n' >"$O/bin/blockdev"
printf '#!/bin/sh\nexec "$@"\n' >"$O/bin/sudo"
printf '#!/bin/sh\necho "cmp $*" >>"$STATE/calls"\nexec /usr/bin/cmp -n "$2" "$3" "$STATE/written"\n' >"$O/bin/cmp"
chmod +x "$O"/bin/*
export STATE=$O/dev PATH="$O/bin:$PATH"
bad=0
try() { # name, typed answer, expected status, expected message, arguments...
	name=$1 typed=$2 want=$3 msg=$4; shift 4
	rm -f "$STATE/calls" "$STATE/written"; : >"$STATE/calls"
	echo "$typed" | R= "$O/scripts/build_and_install_usb.sh" --no-build "$@" >"$O/$name.log" 2>&1; got=$?
	why=; [ $got = "$want" ] || why="status $got"
	grep -qF -- "$msg" "$O/$name.log" || why="$why, no message '$msg'"
	[ "$want" = 0 ] || [ ! -e "$STATE/written" ] || why="$why, IT WROTE"
	[ -z "$why" ] || { bad=1; echo "FAIL usb-installer $name: $why"; tail -3 "$O/$name.log"; }
}
try none '' 2 'image-only'
try both '' 2 'image-only' --image-only --device /dev/fakeusb
try compat '' 1 'is 0 or 1' --image-only --freebsd-compat=2
try size '' 1 'data-size' --image-only --data-size 12X
try mesa '' 1 'needs --freebsd-compat=1' --image-only --mesa
try flagvalue '' 2 'image-only' --image-only=yes
try root /dev/fakeroot 1 'in use by this computer: /.' --device /dev/fakeroot
try rootforced /dev/fakeroot 1 'in use by this computer: /.' --device /dev/fakeroot --allow-non-removable
try swap /dev/fakeswap 1 'in use by this computer' --device /dev/fakeswap --allow-non-removable
try luks /dev/fakeluks 1 'crypt volume' --device /dev/fakeluks
try fixed /dev/fakefixed 1 'not a removable disk' --device /dev/fakefixed
try partition /dev/fakeusb1 1 'not a whole disk' --device /dev/fakeusb1
try missing /dev/nothing 1 'not a whole disk' --device /dev/nothing
try outside x 1 'not a path in /dev' --device /etc/passwd
try readonly /dev/fakero 1 'write-protected' --device /dev/fakero
D='--data-size 8M'
# shellcheck disable=SC2086
{
	try tiny /dev/faketiny 1 'too small' $D --device /dev/faketiny
	try yes yes 1 'nothing was written' $D --device /dev/fakeusb
	try empty '' 1 'nothing was written' $D --device /dev/fakeusb
	touch "$STATE/swapped"
	try swapped /dev/fakeusb 1 'another disk' $D --device /dev/fakeusb
	rm "$STATE/swapped"
	try fixedforced /dev/fakefixed 0 'is ready' $D --device=/dev/fakefixed --allow-non-removable
	try ssd /dev/fakessd 0 'is ready' $D --device /dev/fakessd
	try stick /dev/fakeusb 0 'is ready' $D --device /dev/fakeusb
}
/usr/bin/cmp -s "$STATE/written" "$O/build/sanguinalis-usb.img" || { bad=1; echo "FAIL usb-installer: other bytes written"; }
[ "$(grep -vc '^lsblk' "$STATE/calls")" = 4 ] && [ "$(grep -v '^lsblk' "$STATE/calls" | head -2 | cut -d' ' -f1,2 | tr '\n' ' ')" = "umount /dev/fakeusb1 dd if=$O/build/sanguinalis-usb.img " ] ||
	{ bad=1; echo "FAIL usb-installer: not umount, dd, blockdev, cmp:"; grep -v '^lsblk' "$STATE/calls"; }
[ $bad = 0 ] && echo "ok   usb-installer"
exit $bad
