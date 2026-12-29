# Decisions

Each entry is the simplest reproducible option that met the goal; alternatives are noted where they matter.

1. **Toolchain in the repo.** The host had no `blood` or QEMU. `scripts/setup.sh` fetches pinned Blood 0.0.25 (SHA-256 checked), QEMU 8.2.2 (unpacked from Ubuntu packages, not installed) and FreeBSD 15.0 files into gitignored `.toolchain/`. Nothing outside the repo is modified.
2. **Branch.** Work is on `claude/wizardly-meitner-rh2l6g`, the branch this environment allows pushes to, in place of the suggested `blood-os-poc`.
3. **ABI target: FreeBSD 15.0-RELEASE amd64** (`__FreeBSD_version` 1500068), static ELF64 `ET_EXEC`, `EI_OSABI = 9`, ino64 `struct stat`/`dirent`. Layouts and numbers come from the `release/15.0.0` source tag.
4. **Freestanding Blood via `--emit ir`.** Blood 0.0.25 has no freestanding target. `scripts/build.sh` exports LLVM IR, discards the hosted `entry` and `rt` shards, internalises everything except the three C entry points, and runs `opt -Oz` + `llc` without SSE/x87. No Blood runtime is linked.
5. **Entry points are `@c_fn(signal_safe: true)`.** `@export` wrappers pull in TLS and `setjmp`; signal-safe ones are bare C functions.
6. **Boot: PVH ELF64 note**, loaded directly by `qemu -kernel`. No bootloader binary; gives memory map, command line and ramfs module in one struct.
7. **RAM is a slice.** Blood receives physical memory as `mut ram: [u8]` (index = physical address), so page tables, ELF loading and user copies are bounds-checked safe code that host tests run on a `Vec<u8>`. `std.Unsafe` is not used anywhere. The kernel image and RAM have separate virtual windows because Blood traps on overlapping `mut` arguments.
8. **`Hw` is the only effect.** Console, exit, MSRs, CR3, FXSAVE, TSC and CR2. The `Metal` layer forwards to the `extern service Asm` (boot.S); tests provide `FakeHw`, which records output and register state. Memory, VFS and syscalls need no effect of their own because their whole state is passed in as `Kernel` and `ram`.
9. **Page tables are the VMA list.** Lazy pages are non-present PTEs with a software bit; an `OWN` bit marks process-private frames. This removes a separate region structure and per-frame refcounts. Read-only file pages alias the ramfs image.
10. **One kernel stack, no kernel threads.** A thread control block is a saved trap frame + FXSAVE area; a switch is a copy done in Blood. Scheduling is cooperative round-robin, and a blocking syscall is restarted (`rip -= 2`) after yielding.
11. **Fixtures.** `nologin` is the untouched static binary from the 15.0 release image. The release ships `echo`, `ls` and `sh` as dynamic executables only (dynamic linking is a non-goal), so those and `cat` are linked `-static` from the unmodified 15.0 sources against the official 15.0 `libc.a`.
12. **At most 1 GiB of RAM.** One page directory of 2 MiB pages maps it; more would need more boot tables for no benefit to the goal. Memory above it is ignored, and a boot image placed there stops the boot with `boot: error 27`.
13. **W^X without exceptions.** `mmap`, `mprotect` and ELF segments that ask for write and execute together are refused (EACCES, or a failed exec).
14. **ENOSYS is one shared path** that logs the number, so an unsupported program says what it lacks. Fixed answers are listed as stubs in `COMPAT_MATRIX.md`.
15. **Large reservations.** One mapping may reserve at most 8 times the RAM size, so a single call cannot fill memory with page tables.
16. **stdout and stderr share the serial console.** `scripts/smoke.sh` logs them together, with the exit status and ENOSYS trace next to them.
17. **Size.** `-Oz`, internalised IR, section GC, ICF, no trap-site strings, and 16-byte file alignment (the PVH loader copies segments, so page-aligned file offsets are padding).

## Stage 3

18. **Branch.** `sanguinalis-stage3` starts from `main`, the latest green commit. The `sanguinalis-stage2` and `blood-os-poc` branches named in the brief do not exist.
19. **Native ABI first; `SANGUINALIS_COMPAT_FREEBSD=0` is the default.** `kernel/sys.blood` holds the shared semantics, `kernel/native.blood` the native call table and `kernel/fbsd.blood` the optional personality. Entry 3 now describes that personality only.
20. **Native call convention.** `syscall` with a dense number in `rax`, arguments in `rdi rsi rdx r10 r8 r9`, and a value or `-errno` back in `rax`. Flag, errno and signal numbers are the BSD ones; structures are fixed-size and native. The process start-up block is the usual argc/argv/envp/auxv. There are no native signal handlers: `kill` ends a process, and handlers exist only for FreeBSD programs.
21. **Personality is chosen per program by its ELF brand** (`EI_OSABI`): `S` (0x53) for native, 9 for FreeBSD. Anything else, or 9 in a default build, is refused with ENOEXEC. The native `cc` brands its output, as BSD's `brandelf` does.
22. **FreeBSD files live in `/compat/freebsd`** and shadow the same path for FreeBSD programs only, as FreeBSD does for its own compat ABIs.
23. **Flags are generated constants.** `scripts/config.sh` writes `kernel/config.blood` (gitignored) and the optimiser drops what a false flag guards. `scripts/build.sh` fails if a native kernel has any FreeBSD function, before or after inlining, or the string "FreeBSD".
24. **Native toolchain.** Target `x86_64-unknown-sanguinalis`, sysroot `build/sysroot`, driver `x86_64-unknown-sanguinalis-cc`: clang and lld with `-Oz`, LTO, section GC, static `ET_EXEC`, separate W^X segments. The libc is a small original one rather than FreeBSD's, whose start-up expects FreeBSD system calls; it keeps BSD numbers and names.
25. **Reference-counted frames.** One `u16` per frame records owners, so fork shares writable pages and copies on the first write. Full pages of a program file, writable data included, start as copy-on-write aliases of the file. This replaces the eager copy in entry 9.
26. **Dynamic FreeBSD programs use FreeBSD's own linker.** The kernel maps the program at 0x10000000 and `ld-elf.so.1` at 0x700000000, and passes the auxiliary vector; there is no address randomisation yet.
27. **Waiting is one mechanism.** A call that would block returns the internal code BLOCK; the process is parked with an optional deadline and the call restarts when anything changes. `poll`, `select`, `kqueue` and sleeping all use it.
28. **Terminals share one line discipline** for the serial console and four ptys, with BSD `termios` and ioctl numbers in both ABIs.
29. **One kernel stack of 32 KiB**, and the build refuses any function whose frame exceeds 6 KiB. An accidental by-value copy of the process table overflowed the stack once.
30. **Two boot paths, one kernel image.** QEMU enters through the PVH note, UEFI through the Limine protocol; both reach the same 64-bit code, which builds the final page tables. Entry 6 now describes only the QEMU path. Segments are page-aligned in the file because Limine requires it.
31. **Address space.** All RAM is mapped once at 0xffff800000000000 and handed to Blood as the `ram` slice, so entries 7 and 12 (one GiB) no longer limit memory. Device registers have a separate uncached window filled on demand. The kernel image keeps its own W^X window.
32. **Interrupts only in user mode and in idle.** The kernel runs with interrupts off and has no re-entrancy. The local APIC timer ticks at 250 Hz, preempts, and polls every device, so a driver works even if its MSI does not arrive; MSI and MSI-X only lower latency. All devices share one vector. The 8259 is masked and the I/O APIC is unused.
33. **ACPI without an interpreter.** Tables give the timer port, CPU count, PCIe configuration space, reset register, and the S5 sleep type found by its byte pattern.
34. **ext2 for `/data`** rather than FAT32: it has inodes, holes and real file semantics, `mkfs.ext2`, `e2fsck` and `debugfs` check it independently, and the code is about the same size. Only 4 KiB blocks and the features `filetype`, `sparse_super` and `large_file` are accepted; a journal or hashed directories make the mount fail rather than risk damage.
35. **The page cache is the file.** A file's contents are a small tree of pages in the page-table format, filled from disk on first use; mapping a file shares those pages. RAM files use the same tree. The boot image stays one immutable run, so its files are read-only (EROFS).
36. **Write-back.** Changes reach the disk on `sync`, `fsync` (which syncs everything), power-off, reboot, exit of init, memory pressure, or after five seconds. Data goes before metadata, inside a "not clean" mark in the superblock. A power cut can lose the last seconds and may need `e2fsck`.
37. **Block transfers are synchronous**, one page at a time and polled. The whole kernel waits, which keeps every driver to about a hundred lines and avoids any locking or request queue.
38. **Only a disk that says so is mounted.** The kernel mounts, and therefore writes, only a GPT partition named `sanguinalis-data` or a whole disk with the ext2 label `sanguinalis`.
39. **USB is xHCI with devices on root ports.** No external hubs; the storage class is bulk-only SCSI.
