#!/bin/sh
# Build the whole system from source into one bootable USB image, and optionally write it to a stick.
#
#   build_and_install_usb.sh [--freebsd-compat=0|1] [--data-size SIZE] [--firmware] [--mesa] [--no-build] --image-only
#   build_and_install_usb.sh [the same options] --device /dev/sdX [--allow-non-removable]
#
# --image-only           only make build/sanguinalis-usb.img
# --device /dev/sdX      also write it there: EVERYTHING ON THAT DISK IS LOST. Asks for the path to be typed again
# --freebsd-compat=1     include the FreeBSD 15.0/amd64 personality and programs (default 0)
# --data-size SIZE       persistent /data partition, such as 256M (default) or 4G
# --firmware             put AMD's firmware for the RX 6700 on /data (downloads 475 MB once)
# --mesa                 put Mesa on /data (needs --freebsd-compat=1; builds it once, takes minutes)
# --no-build             use the kernel and programs as they were last built
#
# Only writing to the device may need root; the script calls sudo for that part alone, so run it as yourself.
set -eu
. "$(dirname "$0")/env.sh"
IMG=$R/build/sanguinalis-usb.img
die() { echo "$(basename "$0"): $*" >&2; exit 1; }
usage() { sed -n '4,15s/^# \{0,1\}//p' "$0" >&2; exit 2; }

compat=0 dev= only=0 size=256M build=1 fixed=0 DATA=
while [ $# -gt 0 ]; do
	case $1 in
	--*=*) o=$1; shift; set -- "${o%%=*}" "${o#*=}" "$@"; eq=1 ;;
	*) eq=0 ;;
	esac
	case $1 in
	--freebsd-compat | --device | --data-size) [ $# -gt 1 ] || usage ;;
	*) [ $eq = 0 ] || usage ;;
	esac
	case $1 in
	--freebsd-compat) compat=$2; shift ;;
	--device) dev=$2; shift; [ -n "$dev" ] || usage ;;
	--data-size) size=$2; shift ;;
	--image-only) only=1 ;;
	--no-build) build=0 ;;
	--allow-non-removable) fixed=1 ;;
	--firmware) DATA="$DATA firmware" ;;
	--mesa) DATA="$DATA mesa" ;;
	*) usage ;;
	esac
	shift
done
case $compat in 0 | 1) ;; *) die "--freebsd-compat is 0 or 1" ;; esac
case $only$dev in 0 | 1/*) usage ;; esac # exactly one of them
case $DATA$compat in *mesa*0) die "--mesa needs --freebsd-compat=1: Mesa is a FreeBSD program here" ;; esac
n=${size%[MmGg]}
case $n in '' | *[!0-9]* | 0*) die "--data-size is a number of MiB, or like 512M or 4G" ;; esac
[ ${#n} -le 6 ] || die "--data-size is too big"
case $size in *[Gg]) mib=$((n * 1024)) ;; *) mib=$n ;; esac
[ "$mib" -ge 8 ] && [ "$mib" -le 262144 ] || die "--data-size must be between 8M and 256G"
export SANGUINALIS_COMPAT_FREEBSD=$compat DATA
. "$R/scripts/env.sh" # again, now that the variant is known

field() { lsblk -bdno "$1" "$dev" 2>/dev/null | tr -d ' '; }
# Everything that must hold before anything is written. Runs before the build, so that mistakes show at once, and
# again right before writing.
check_device() {
	case $dev in /dev/*) ;; *) die "$dev is not a path in /dev" ;; esac
	[ "$(field TYPE)" = disk ] || die "$dev is not a whole disk (a partition, or not there)"
	[ "$(field RO)" = 0 ] || die "$dev is write-protected"
	lsblk -nro TYPE,MOUNTPOINT "$dev" | while read -r type at; do
		case $type in disk | part) ;; *) die "$dev holds a $type volume that is in use" ;; esac
		case $at in
		'' | /media/* | /run/media/* | /mnt | /mnt/*) ;;
		*) die "$dev is in use by this computer: $at. It will not be overwritten" ;;
		esac
	done || exit 1
	if [ "$(field RM)" != 1 ] && [ "$(field TRAN)" != usb ] && [ $fixed = 0 ]; then
		die "$dev is not a removable disk. If you are sure, add --allow-non-removable"
	fi
}
identity() { lsblk -bdno SIZE,MODEL,SERIAL "$dev"; }
[ -z "$dev" ] || { command -v lsblk >/dev/null || die "lsblk is missing"; check_device; was=$(identity); }

if [ $build = 1 ]; then
	"$R/scripts/setup.sh"
	"$R/scripts/all.sh" "$compat"
	case $DATA in *firmware*) "$R/scripts/firmware.sh" ;; esac
	case $DATA in *mesa*) "$R/scripts/mesa.sh" ;; esac
fi
[ -s "$K/kernel.elf" ] && [ -s "$K/ramfs.img" ] || die "nothing is built yet: leave out --no-build"
"$R/scripts/usbimg.sh" "$IMG" "$mib" /bin/sh /etc/rc.desktop
export LD_LIBRARY_PATH="$T/tools3/usr/lib/x86_64-linux-gnu"
"$T/tools3/usr/sbin/sfdisk" --verify "$IMG"
"$T/tools3/usr/sbin/sfdisk" -l "$IMG"
unset LD_LIBRARY_PATH
bytes=$(stat -c %s "$IMG")
[ -n "$dev" ] || { echo "to write it to a stick: scripts/build_and_install_usb.sh --no-build --freebsd-compat=$compat --data-size ${mib}M --device /dev/sdX"; exit; }

check_device
[ "$(identity)" = "$was" ] || die "$dev is another disk than when this began"
[ "$(field SIZE)" -ge "$bytes" ] || die "$dev is too small: the image has $bytes bytes"
echo
lsblk -o NAME,SIZE,RM,TRAN,MODEL,SERIAL,FSTYPE,LABEL,MOUNTPOINT "$dev"
echo
echo "ALL DATA on $dev will be lost. Type the device path to go on:"
read -r answer || answer=
[ "$answer" = "$dev" ] || die "that is not $dev; nothing was written"
SUDO=; [ "$(id -u)" = 0 ] || SUDO=sudo
lsblk -nrpo NAME,MOUNTPOINT "$dev" | while read -r name at; do [ -z "$at" ] || $SUDO umount "$name"; done
$SUDO dd if="$IMG" of="$dev" bs=4M conv=fsync status=progress
sync
$SUDO blockdev --flushbufs "$dev"
$SUDO cmp -n "$bytes" "$IMG" "$dev" || die "$dev does not read back what was written"
echo "$dev is ready: boot it in UEFI mode, with Secure Boot off"
