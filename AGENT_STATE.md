# Agent state

## Stage 3 (branch `sanguinalis-stage3`)

All eleven milestones are done. Next step: write the image to a real stick and boot the target machine (README, "Build a USB stick"); then `gpu check` and, with nothing unsaved, `gpu start`. Open defect and hardware gaps: `BLOCKERS.md`.

Last build of `scripts/build_and_install_usb.sh --image-only`, bytes:

| `SANGUINALIS_COMPAT_FREEBSD` | text | data | bss | `kernel.elf` | `ramfs.img` | USB image, 256 MiB of data |
|---|---|---|---|---|---|---|
| 0 | 133054 | 592 | 407424 | 140416 | 180224 | 312475648 |
| 1 | 156868 | 592 | 407424 | 164992 | 10952704 | 322961408 |

Sections by `readelf -S`, sizes in hexadecimal: `.text` 1f846 / 24ce4, `.rodata` f60 / 17c8, `.data` 250, `.bss` 63780, `.note` 18.

Kernel size in bytes, `SANGUINALIS_COMPAT_FREEBSD=0` then `=1`:

| Milestone | text 0 | data 0 | bss 0 | file 0 | text 1 | data 1 | bss 1 | file 1 | Acceptance |
|---|---|---|---|---|---|---|---|---|---|
| 1 native ABI and toolchain | 21512 | 184 | 131584 | 25320 | 29587 | 184 | 131584 | 33512 | `scripts/test.sh`, `scripts/all.sh`, `scripts/smoke.sh` pass |
| 2 dynamic binaries, copy-on-write, terminals | 30411 | 184 | 213504 | 33512 | 45413 | 184 | 213504 | 49896 | `scripts/test.sh` 27 of 27 in both variants, `scripts/smoke.sh` 18 of 18 |
| 3 preemption, >4 GiB memory, UEFI, ACPI, PCI | 38348 | 544 | 239424 | 50256 | 53392 | 544 | 239424 | 62544 | `scripts/test.sh` 26 of 26, `scripts/smoke.sh` 23 of 23: `stress` (8 children, 0 leaked frames) on PVH and UEFI, 128 MiB to 16 GiB |
| 4 block drivers, ext2 `/data`, GPT image | 72192 | 592 | 403264 | 83072 | 89230 | 592 | 403264 | 99456 | `scripts/test.sh` 28 of 28, `scripts/smoke.sh` 26 of 26. `scripts/disk_test.sh` writes, powers off, checks with `e2fsck`, boots again and compares, on virtio-blk, NVMe and USB storage (16 MiB data: image 60817408 bytes) |
| 5 USB HID, virtio-input, `/dev/input0` | 76608 | 592 | 403264 | 87168 | 93666 | 592 | 403264 | 103552 | `scripts/test.sh` 31 of 31, `scripts/smoke.sh` 31 of 31. `scripts/input_test.py` sends keys, movement, buttons and wheel through USB and virtio devices, and hot-plugs a keyboard, with QEMU's PS/2 controller switched off |
| 6 virtio-net, r8169, IPv4/TCP/UDP, sockets | 98421 | 592 | 403264 | 107648 | 116389 | 592 | 403264 | 124032 | `scripts/test.sh` 34 of 34 (TCP under random loss and reordering, malformed packets, 12 seeds each), `scripts/smoke.sh` 33 of 33. `scripts/net_test.py`: DHCP, ping, DNS, 3 MB HTTP download and three parallel uploads, compared byte for byte, on virtio-net and on the r8169 driver with an RTL8139C+ |
| 7 Intel HDA, `/dev/audio0` graph | 105813 | 592 | 403264 | 115840 | 123634 | 592 | 403264 | 132224 | `scripts/test.sh` 36 of 36, `scripts/smoke.sh` 37 of 37. `scripts/audio_test.py` checks the WAV file QEMU records: 440 Hz, amplitude, no gaps, two tones mixed, two recorders with equal samples, and silence without a card |
| 8 framebuffer, console, desktop | 111772 | 592 | 407424 | 119936 | 129652 | 592 | 407424 | 140416 | `scripts/test.sh` 38 of 38, `scripts/smoke.sh` 39 of 39. `scripts/gui_test.py` boots through UEFI, clicks and types in the desktop, reads the text back from the screen, and leaves `build/desktop_test.ppm` |
| 9 `/dev/dri`, threads, Mesa | 121956 | 592 | 407424 | 128128 | 145364 | 592 | 407424 | 156800 | `scripts/test.sh` 42 of 42, `scripts/smoke.sh` 42 of 42, twice. `scripts/drm_test.py`: a native program sets modes and flips dumb buffers; unmodified Mesa 25.2.8 (GBM, EGL, OpenGL ES 3.1, softpipe) draws a shaded triangle, checked with `glReadPixels` and on the screen (`build/mesa_test.ppm`). `thr`: 446 pthread checks |
| 10 AMD GPU driver, firmware loading | 133054 | 592 | 407424 | 140416 | 156868 | 592 | 407424 | 164992 | `scripts/test.sh` 45 of 45, `scripts/smoke.sh` 43 of 43. Against a software model of the card (`kernel/gpu_tests.blood`), and AMD's real firmware files checked in QEMU (21 pieces, 1955912 bytes); never on a real card. With `CONFIG_AMDGPU_SHIM=0` the native kernel is 121988 bytes of text and has no GPU code |
| 11 USB image and installer | 133054 | 592 | 407424 | 140416 | 156868 | 592 | 407424 | 164992 | `scripts/smoke.sh` 45 of 45. The finished image boots through UEFI, keeps a file over power-off and reboot, and passes `e2fsck`; `sfdisk --verify`, `parted` and `fdisk` accept its GPT. `scripts/usb_test.sh`: 22 cases of the installer against imaginary disks; no real disk was written. A copy of the sources without `.toolchain` built the same kernels, byte for byte, with Mesa and firmware on `/data`, and passed all 45 |

## Stage 2 record

## Milestones and size gate (bytes)

| Milestone | Status | text | data | bss | kernel.elf |
|---|---|---|---|---|---|
| 1 boot handoff | done | 2540 | 184 | 131584 | 13032 |
| 2 kernel primitives + 3 ELF loader and syscalls (one commit) | done | 26313 | 184 | 131584 | 37608 |
| 2 host fakes and fuzzing | done | 26786 | 184 | 131584 | 29416 |
| 4 smoke harness and audit | done | 26786 | 184 | 131584 | 29416 |

Growth after 1 is the whole VFS, process, signal, loader and syscall layer. The host-test work added 473 bytes: the munmap/mprotect fix and the reservation limit. The file shrank because file offsets are no longer page-aligned. BSS is stacks, boot page tables and kernel state.

## Last verification

| Command | Result |
|---|---|
| `scripts/test.sh` | `blood check` ok; 22 of 22 tests passed |
| `scripts/build.sh` | ok, sizes above |
| `scripts/image.sh` | ok |
| `scripts/smoke.sh` | 13 of 13 cases ok (about 1 s); logs in `build/smoke/` |
| All of the above after `scripts/setup.sh` in a fresh clone | ok, 50 s |

Smoke cases: echo, nologin, ls, cat, uname, pwd, a failing command, a missing init, `sh /etc/rc` on `qemu64`, on `max`, with 32 MiB and with 1 GiB, and the refusal of a boot image above 1 GiB. `sh /etc/rc` includes `tests/abi.c` (92 checks, 0 failed).

## Bring-up log

1. PVH entry, page tables, descriptors, serial and Blood `kboot`, by rewriting `--emit ir` output for freestanding use.
2. Frame allocator, page tables as VMA list, processes, ramfs/devfs/pipes, table of syscalls.
3. Static FreeBSD ELF loader, start-up stack, signals. First the unmodified release `nologin`, then `echo`, `ls`, `cat`, and `sh` running a full script.
4. ABI fixture found and fixed: `kill(pid, 0)` and `sigaction(0)` underflow, missing `AMD64_SET_TLSBASE`, `break` return value, indirect syscalls, `sigsuspend`, short pipe writes.
5. Host fuzzing found that `munmap`/`mprotect` over a huge range froze the kernel. Fixed by skipping missing page tables a level at a time.
6. A boot image above 1 GiB now gives `boot: error 27`.

## Active blockers

None for the milestones. Limits and remaining work: `BLOCKERS.md`, `COMPAT_MATRIX.md`.
