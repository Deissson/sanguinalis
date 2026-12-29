# Decisions

Each entry is the simplest reproducible option that met the goal; alternatives are noted where they matter.

1. **Toolchain in the repo.** The host had no `blood` or QEMU. `scripts/setup.sh` fetches pinned Blood 0.0.25 (SHA-256 checked), QEMU 8.2.2 (unpacked from Ubuntu packages, not installed) and FreeBSD 15.0 files into gitignored `.toolchain/`. Nothing outside the repo is modified.
2. **Branch.** Work is on `claude/wizardly-meitner-rh2l6g`, the branch this environment allows pushes to, in place of the suggested `blood-os-poc`.
3. **ABI target: FreeBSD 15.0-RELEASE amd64** (`__FreeBSD_version` 1500068), static ELF64 `ET_EXEC`, `EI_OSABI = 9`, ino64 `struct stat`/`dirent`. Layouts and numbers come from the `release/15.0.0` source tag.
4. **Freestanding Blood via `--emit ir`.** Blood 0.0.25 has no freestanding target. `scripts/build.sh` exports LLVM IR, discards the hosted `entry` and `rt` shards, internalises everything except the three C entry points, and runs `opt -Oz` + `llc` without SSE/x87. No Blood runtime is linked.
5. **Entry points are `@c_fn(signal_safe: true)`.** `@export` wrappers pull in TLS and `setjmp`; signal-safe ones are bare C functions.
6. **Boot: PVH ELF64 note**, loaded directly by `qemu -kernel`. No bootloader binary; gives memory map, command line and ramfs module in one struct.
7. **RAM is a slice.** Blood receives physical memory as `mut ram: [u8]` (index = physical address), so page tables, ELF loading and user copies are bounds-checked safe code that host tests run on a `Vec<u8>`. `std.Unsafe` is not used anywhere. The kernel image and RAM have separate virtual windows because Blood traps on overlapping `mut` arguments.
8. **`Hw` is the only effect.** It is the `extern service` for ports, MSRs, CR3 and FXSAVE; tests provide a fake layer.
9. **Page tables are the VMA list.** Lazy pages are non-present PTEs with a software bit; an `OWN` bit marks process-private frames. This removes a separate region structure and per-frame refcounts. Read-only file pages alias the ramfs image.
10. **One kernel stack, no kernel threads.** A thread control block is a saved trap frame + FXSAVE area; a switch is a copy done in Blood. Scheduling is cooperative round-robin, and a blocking syscall is restarted (`rip -= 2`) after yielding.
11. **Fixtures.** `nologin` is the untouched static binary from the 15.0 release image. The release ships `echo`, `ls` and `sh` as dynamic executables only (dynamic linking is a non-goal), so those and `cat` are linked `-static` from the unmodified 15.0 sources against the official 15.0 `libc.a`.
