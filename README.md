# sanguinalis

A small freestanding x86-64 operating system written in [Blood](https://github.com/anomalyco/blood): its own kernel, native ABI, C toolchain, shell and desktop. An optional build flag adds FreeBSD 15.0/amd64 programs, static and dynamic.

It is a proof of concept. It has only run in QEMU so far, never on a physical machine, and it is not secure or complete: read [BLOCKERS.md](BLOCKERS.md) first.

## Build a USB stick

```sh
scripts/build_and_install_usb.sh --image-only            # everything from source into build/sanguinalis-usb.img
lsblk -o NAME,SIZE,TRAN,MODEL                            # find the stick
scripts/build_and_install_usb.sh --device /dev/sdX       # the same, then write it there. EVERYTHING ON IT IS LOST
```

The first run downloads the toolchain, QEMU and FreeBSD files into `.toolchain/` and installs nothing on the host. It needs a Debian or Ubuntu host with clang, lld and llvm 16 or later, git, curl, python3 and e2fsprogs. Run the script as yourself; it calls `sudo` only to write.

Before writing, the script checks that the disk is removable and not in use by the computer, shows it, and asks for its path to be typed again. Afterwards it reads everything back and compares.

| Option | |
|---|---|
| `--freebsd-compat=1` | include the FreeBSD personality and programs (default 0) |
| `--data-size 4G` | size of the persistent `/data` partition (default 256M) |
| `--mesa` | Mesa with OpenGL ES on the CPU, in `/data/mesa` (needs `--freebsd-compat=1`) |
| `--firmware` | AMD's firmware for the RX 6700, in `/data/firmware/amdgpu` |
| `--no-build` | use what was built last |
| `--allow-non-removable` | permit a disk that is not removable |

An image made this way can also be written by hand: `sudo dd if=build/sanguinalis-usb.img of=/dev/sdX bs=4M conv=fsync status=progress && sync`.

**To boot it**, switch Secure Boot off and choose the stick's UEFI entry. Plug keyboard and mouse straight into the computer, because USB hubs are not supported. The desktop starts by itself; the system part of the stick is never written, and files in `/data` persist. Switch off with the power button in the dock, `poweroff` or `reboot`, so that `/data` is written back.

## Develop

```sh
scripts/setup.sh    # once: the downloads above
scripts/test.sh     # type check and unit tests on the host, both variants
scripts/all.sh      # userland, then both kernels and boot images
scripts/smoke.sh    # boot every test case in QEMU and check the results
scripts/run.sh /bin/sh                                                        # native shell on the serial console
SANGUINALIS_COMPAT_FREEBSD=1 scripts/run.sh /compat/freebsd/bin/ls -la /      # a FreeBSD program
```

`scripts/config.sh` lists the build flags. All default to 1 except `SANGUINALIS_COMPAT_FREEBSD` and the test-only `CONFIG_MEMDISK`; for example, `CONFIG_AMDGPU_SHIM=0 scripts/all.sh` leaves the AMD driver out.

`smoke.sh` includes the tests of disks, input, network, audio, desktop, graphics and the USB image, which also run alone: `disk_test.sh`, `input_test.py`, `net_test.py`, `audio_test.py`, `gui_test.py`, `drm_test.py`, `usb_test.sh`. The Mesa and AMD firmware cases are skipped until `scripts/mesa.sh` and `scripts/firmware.sh` have run.

| Directory | |
|---|---|
| `kernel/` | the kernel; `boot.S` holds all assembly, `*_tests.blood` the unit tests |
| `user/` | native C library, shell, tools and desktop |
| `rootfs/`, `tests/`, `assets/` | scripts in the boot image, FreeBSD test programs, the font |

[COMPAT_MATRIX.md](COMPAT_MATRIX.md) says what works, [DECISIONS.md](DECISIONS.md) why it is built this way, [BLOCKERS.md](BLOCKERS.md) what is missing or broken, and [AGENT_STATE.md](AGENT_STATE.md) how each milestone was checked.

## License

[BSD 2-Clause](LICENSE). It covers this repository only. What the scripts download (Blood, QEMU, FreeBSD, Limine, Mesa, AMD's firmware) keeps its own licenses, and images contain some of it.
