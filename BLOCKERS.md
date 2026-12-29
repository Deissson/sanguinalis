# Blockers and quirks

Nothing here blocks the milestones; each item lists the workaround in use.

## Blood 0.0.25 (pre-alpha)

| Quirk | Symptom | Workaround |
|---|---|---|
| No freestanding target | `blood build` always links a hosted runtime and entry | Export IR with `--emit ir`, drop the `entry` and `rt` shards, link with `lld` (`scripts/build.sh`) |
| Emitted IR pins `target-cpu`, stack probes and 64-byte function alignment | AVX code and large padding in a kernel | `sed` strips those attributes before `opt` |
| Trap calls carry source-site and "blame" records | Several KiB of strings; `.blood_blame` relocations fail to link when discarded | Site argument nulled and blame reports deleted. Every check stays, but a kernel panic prints only the vector and address; look it up in `build/kernel.map` |
| `@export` functions pull in TLS and `setjmp` | Undefined symbols when freestanding | `@c_fn(..., signal_safe: true)` entry points |
| `signal_safe` functions cannot open `provide` | Cannot install a layer in the entry point | Each entry calls a one-line helper that does (`on_boot`, `on_trap`, `on_panic`) |
| A layer cannot implement an `extern service` | `layer_service_mismatch`; the hardware service could not be faked | Ordinary service `Hw`, with layer `Metal` forwarding to `extern service Asm`; it inlines away |
| Two `mut` arguments may not overlap, checked at run time | Kernel state inside the RAM slice traps | The kernel image and RAM have separate virtual windows |
| Stale shards stay in the `--emit ir` output directory | Duplicate symbols | Shards are taken from `MANIFEST.txt` |
| `std.Tape` tests run only on the VM, which stops at 64 MiB | A 2 MiB RAM image exceeds it | The fuzz tests take `seed: u64` and run natively with a small generator (no input shrinking) |
| `(try f()) is .Err(..)` needs the parentheses; test and function names share a namespace | Confusing check errors | Follow both conventions |

The IR rewriting depends on the exact 0.0.25 output. `scripts/setup.sh` pins that release by hash; an upgrade needs `scripts/build.sh` re-checked.

## FreeBSD personality gaps

- Threads: robust mutexes are not recovered when their owner dies, and process-shared pthread objects (`UMTX_OP_SHM`) are refused.
- `exterrctl` (592) and Capsicum are ENOSYS. libc and the base tools carry on without them.
- Private file mappings of a writable file see later writes until the page is touched (POSIX leaves this open).

## Open defect

- **Rare kernel panic with the Mesa client.** Once in about 80 runs of `gl` the kernel stopped with a general-protection fault on the `iretq` that returns to user mode, while the picture was on the screen (`panic d`). The cause is not known. The panic message now prints the user state being entered, for the next occurrence.

## Hardware support gaps

1. **Nothing here has run on a physical machine.** Everything is checked in QEMU 8.2.2 with software emulation, without KVM.
2. x2APIC mode is implemented but QEMU 8.2's software CPU does not offer it, so only the xAPIC path has run.
3. One CPU runs. The other cores are counted from the MADT and left stopped.
4. No Meltdown or Spectre mitigations: user processes share page tables with the kernel's map of all RAM, and Coffee Lake CPUs are affected by Meltdown. Do not run untrusted code. SMEP, SMAP, UMIP and W^X are on when the CPU has them.
5. The date comes from the UEFI firmware at boot. Under direct QEMU boot it is unknown, and continues from the last write to `/data`.
6. A kernel panic is shown on the screen only while the text console owns it; otherwise only on the serial console.

## Network gaps

- The Realtek gigabit chips (RTL8168/8111 and relatives) are recognised by PCI id and set up, but only the shared ring code has run, on QEMU's RTL8139C+. The PHY is used as the firmware left it, without Realtek's PHY firmware patches. The 2.5G RTL8125 is not supported.
- IPv4 only: no IPv6, fragments, routing table or packet filter. One interface.
- DHCP leases are not renewed.

## Desktop gaps

- One screen, in the mode the firmware chose; only 32-bit BGRX modes. The font does not scale, so text is small on 4K displays.
- US keyboard layout only. One xHCI controller is driven; devices on a second one are not seen.
- No clipboard, no window protocol for other programs, at most four terminals (the kernel has four pseudo-terminals).

## Graphics gaps

- Rendering is by the CPU: Mesa's softpipe, no LLVM and therefore no llvmpipe. virtio-gpu and virgl are not driven.
- Scan-out copies the picture and has no vertical blank, so it can tear. No hardware cursor, planes or atomic mode setting.
- A native program cannot link Mesa: its libraries are FreeBSD binaries and need the kernel with `SANGUINALIS_COMPAT_FREEBSD=1`.
- OpenGL programs take the whole screen; there is no way yet to show them in a desktop window.

## Audio gaps

- Tested on QEMU's HDA codecs only. For Realtek codecs the driver walks the codec's own graph, opens every wired analog output at 0 dB and switches on external amplifiers; codec-specific fix-ups that some boards need are not included.
- Playback only: no microphone or line input, no HDMI/DisplayPort audio, no jack detection, no USB audio (isochronous transfers are not implemented in the xHCI driver).

## Storage gaps

- USB devices behind a hub are not found (keyboards with a built-in hub included), 4Kn disks are refused, and only NVMe namespace 1 is used.
- Files stop at 1 GiB; the table of known files and directories holds 1024, so one directory with more entries than that cannot be opened. Names over 57 bytes are not shown.
- There is no journal: after a power cut run `e2fsck` on the data partition.

## Not verified

- FreeBSD output was not compared side by side with a real FreeBSD system; expectations come from the 15.0 sources.
