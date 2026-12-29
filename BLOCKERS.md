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

## Needed for dynamically linked binaries

The release's own `echo`, `ls` and `sh` are dynamic, so only static builds of them run here.

1. Load `PT_INTERP` (`/libexec/ld-elf.so.1`) and `ET_DYN` images at a chosen base, and set `AT_BASE`.
2. Put `ld-elf.so.1`, `libc.so.7`, `libsys.so.7` and friends in the image. Raise the 32-byte name and 96-node limits if needed.
3. Reuse of freed mmap addresses, and whatever calls rtld needs beyond the current set (the ENOSYS trace will name them).
4. Private file mappings, which rtld relies on, already work.

## Needed for real hardware

1. A boot path other than PVH: `qemu -kernel` loads it directly, but firmware needs a UEFI or Multiboot2 loader that fills the same start-info struct.
2. UART initialisation, or a framebuffer console. The kernel assumes a ready 16550 at 0x3f8 and halts through QEMU's `isa-debug-exit`.
3. Interrupts: a timer for preemption, and idle `hlt`. Today a program that never makes a system call cannot be stopped, and the kernel spins when every process is blocked.
4. A calibrated TSC and a wall clock.
5. More than 1 GiB of RAM (one page directory maps it today), PCI and a disk driver, SMEP/SMAP, and Meltdown/Spectre mitigations. None of these exist.

## Not verified

- Only QEMU 8.2.2 with software emulation (`qemu64` and `max`) was used: no KVM and no physical machine.
- Output was not compared side by side with a real FreeBSD system; expectations come from the 15.0 sources.
