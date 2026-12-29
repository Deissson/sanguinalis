# Compatibility matrix

**ABI: FreeBSD 15.0-RELEASE amd64** (`__FreeBSD_version` 1500068). Static ELF64, `ET_EXEC`, `EI_OSABI` 9; ino64 `struct stat`/`dirent`; `syscall` instruction; errors return carry set with errno in `rax`. No other BSD, version or architecture is supported.

*Implemented*: behaves as documented within the limits below. *Partial*: the listed subset works. *Stub*: fixed answer, no real behaviour. Everything not listed is **ENOSYS** and prints `ENOSYS <number>` on the console.

## System calls

| # | Call | Status | Notes |
|---|---|---|---|
| 0, 198 | syscall, __syscall | Implemented | indirect call |
| 1 | exit | Implemented | |
| 2 | fork | Implemented | eager copy of private pages |
| 66 | vfork | Partial | behaves as fork |
| 3, 4 | read, write | Implemented | pipe writes over 4096 bytes may be short |
| 120, 121 | readv, writev | Implemented | |
| 5, 499 | open, openat | Partial | create, append, truncate, exclusive, directory, cloexec; modes are ignored |
| 6 | close | Implemented | |
| 7 | wait4 | Partial | pid or any child, `WNOHANG`; no process groups, `rusage` is not written |
| 12, 13 | chdir, fchdir | Implemented | |
| 17 | break | Implemented | |
| 20, 39 | getpid, getppid | Implemented | |
| 24, 25, 43, 47, 253 | getuid, geteuid, getegid, getgid, issetugid | Stub | always 0 (root) |
| 33, 489 | access, faccessat | Partial | existence only |
| 37 | kill | Partial | single pid; no groups or permissions |
| 54 | ioctl | Stub | ENOTTY for every open descriptor, so programs see a non-terminal |
| 58 | readlink | Stub | EINVAL: there are no symlinks |
| 59 | execve | Partial | static ELF only, 64 KiB of arguments; the kernel does not run `#!` files |
| 73 | munmap | Implemented | |
| 74 | mprotect | Partial | write+execute together is refused with EACCES |
| 75 | madvise | Stub | accepted, ignored |
| 90 | dup2 | Implemented | |
| 92 | fcntl | Partial | F_DUPFD(_CLOEXEC), F_GETFD/SETFD, F_GETFL/SETFL; no locks |
| 165 | sysarch | Partial | AMD64_SET_FSBASE, AMD64_SET_TLSBASE |
| 191, 192, 513 | pathconf, fpathconf, lpathconf | Stub | EINVAL |
| 202 | __sysctl | Partial | ostype, osrelease, version, hostname, osreldate, machine, machine_arch, ncpu, pagesize |
| 232 | clock_gettime | Stub | every clock returns uptime, taking the TSC as 1 GHz; `ls -l` dates are 1970 |
| 326 | __getcwd | Implemented | |
| 340, 341 | sigprocmask, sigsuspend | Implemented | signals 1–32 |
| 416, 417 | sigaction, sigreturn | Partial | signals 1–32, `SA_SIGINFO` frames; no `sigaltstack`; a blocked call always restarts after a handler |
| 477 | mmap | Partial | anonymous, guard, fixed, private file, read-only shared file; address hints are ignored, writable `MAP_SHARED` is ENOTSUP |
| 478 | lseek | Implemented | SET, CUR, END |
| 542 | pipe2 | Partial | `O_CLOEXEC` |
| 551, 552 | fstat, fstatat | Partial | type, size, inode, link count; owners 0, times 0 |
| 554 | getdirentries | Implemented | |
| 563 | getrandom | Stub | xorshift seeded from the TSC. **Not cryptographic** |
| 569 | copy_file_range | Stub | EINVAL: callers fall back to read/write |

`uname(3)` works through `__sysctl`; `getcwd(3)` through `__getcwd`; FreeBSD 15 has no separate `uname` call.

ENOSYS seen while running the programs below (none stopped them): 49 getlogin, 97 socket, 116 gettimeofday, 133 sendto, 487 cpuset_getaffinity, 592 exterrctl, and the Capsicum calls 516, 533, 534, 536. `tests/abi.c` calls 700 on purpose.

## Loader and process start-up

| Feature | Status | Notes |
|---|---|---|
| Static `ET_EXEC` | Implemented | lazy BSS, read-only pages shared with the boot image |
| W^X | Implemented | a segment that is writable and executable is refused |
| argc/argv/envp/auxv, `rdi`, stack alignment | Implemented | |
| Thread-local storage | Implemented | libc sets it through `sysarch` |
| x87/SSE state | Implemented | FXSAVE per process; AVX is not enabled |
| `PT_INTERP` (dynamic executables), static PIE | Refused | ENOEXEC; see `BLOCKERS.md` |
| Threads (`thr_*`, `_umtx_op`) | ENOSYS | |

## File system

| Feature | Status |
|---|---|
| ramfs from the boot image, create/append/truncate in RAM | Implemented |
| `/dev/console`, `/dev/null`, `/dev/zero`, `/dev/random`, `/dev/urandom` (not cryptographic) | Implemented |
| unlink, mkdir, rename, links, permissions, times | ENOSYS or ignored |

## Limits

One CPU, no interrupts, cooperative scheduling: a program that never makes a system call is never preempted. RAM must be at most about 1 GiB. 16 processes, 24 descriptors each, 64 open files, 96 file nodes, 32-byte names, 1 MiB stacks. `stdout` and `stderr` both go to the serial console.

## Programs run by `scripts/smoke.sh`

| Program | Origin | Result |
|---|---|---|
| `/usr/sbin/nologin` | **untouched binary** from the 15.0 release image | runs to completion, status 1 as on FreeBSD |
| `echo`, `ls`, `cat`, `pwd`, `uname` | unmodified 15.0 sources, linked `-static` with the official 15.0 `libc.a` | pass |
| `sh` | same, without line editing/history | runs `rootfs/etc/rc`: pipes, redirection, traps, subshells, background jobs |
| `abi` | `tests/abi.c` | 92 checks, 0 failed |
