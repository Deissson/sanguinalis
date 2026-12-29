# Compatibility matrix

Two system-call interfaces share one kernel. The **native** one is always present. The **FreeBSD 15.0-RELEASE amd64** one (`__FreeBSD_version` 1500068, ELF64, `EI_OSABI` 9, static and dynamic) exists only with `SANGUINALIS_COMPAT_FREEBSD=1`; its files live under `/compat/freebsd`. No other BSD, version or architecture is supported.

*Implemented*: behaves as documented within the limits below. *Partial*: the listed subset works. *Stub*: fixed answer, no real behaviour. Everything not listed is **ENOSYS** and prints `ENOSYS <number>` on the console.

## Native system calls

Numbers and structures: `user/include/sanguinalis/syscall.h` and `sanguinalis.h`. Checked by `user/tests/abi.c`.

| # | Call | Status |
|---|---|---|
| 0–19 | exit read write open close seek stat readdir pipe dup2 fork exec wait map unmap protect chdir getcwd getpid kill | Implemented |
| 20–23 | clock (0: ns since boot, 1: Unix time in ns), sleep, poll, ctl (terminals, `FIONBIO`, `FIONREAD`) | Implemented |
| 24–26 | mkdir, unlink (files and empty directories), rename | Implemented |
| 27, 28 | sync, power (1 off, 0 reset) | Implemented |
| 29, 38 | info, setpgid | Implemented |
| 30–37 | socket, bind, listen, accept, connect, sendto, recvfrom, sockopt (options, `shutdown`) | Implemented: IPv4 TCP, UDP, ICMP echo |

There are no native signal handlers: a signal ends the process or is ignored.

## FreeBSD system calls (`SANGUINALIS_COMPAT_FREEBSD=1`)

| # | Call | Status | Notes |
|---|---|---|---|
| 0, 198 | syscall, __syscall | Implemented | indirect call |
| 1 | exit | Implemented | |
| 2 | fork | Implemented | copy-on-write; `MAP_SHARED` memory stays shared |
| 66 | vfork | Partial | behaves as fork; copy-on-write makes that cheap |
| 3, 4 | read, write | Implemented | pipe writes over 4096 bytes may be short |
| 120, 121 | readv, writev | Implemented | |
| 5, 499 | open, openat | Partial | create, append, truncate, exclusive, directory, cloexec; modes are ignored |
| 6 | close | Implemented | |
| 10, 137, 503 | unlink, rmdir, unlinkat | Implemented | no permission checks |
| 128, 501 | rename, renameat | Implemented | within one file system |
| 136, 496 | mkdir, mkdirat | Implemented | modes are ignored |
| 36, 95, 550 | sync, fsync, fdatasync | Implemented | each writes everything back |
| 479, 480 | truncate, ftruncate | Implemented | up to 1 GiB |
| 7 | wait4 | Partial | pid, group or any child, `WNOHANG`; `rusage` is not written |
| 12, 13 | chdir, fchdir | Implemented | |
| 17 | break | Implemented | |
| 20, 39 | getpid, getppid | Implemented | |
| 24, 25, 43, 47, 253 | getuid, geteuid, getegid, getgid, issetugid | Stub | always 0 (root) |
| 33, 489 | access, faccessat | Partial | existence only |
| 37 | kill | Partial | pid, group, everyone; no permissions |
| 54 | ioctl | Partial | terminals (`termios`, window size, foreground group, pty naming), `FIONBIO`, `FIOCLEX`, `FIONREAD`; ENOTTY otherwise |
| 97, 98, 104, 106, 30, 541, 134 | socket, connect, bind, listen, accept, accept4, shutdown | Implemented | AF_INET stream and datagram, `SOCK_CLOEXEC`, `SOCK_NONBLOCK`; other families EAFNOSUPPORT |
| 133, 29 | sendto, recvfrom | Partial | `MSG_DONTWAIT`; other flags are ignored; datagrams up to 1472 bytes |
| 105, 118 | setsockopt, getsockopt | Partial | common options accepted without effect; `SO_ERROR`, `SO_TYPE` |
| 31, 32 | getpeername, getsockname | Implemented | |
| 41, 90 | dup, dup2 | Implemented | |
| 49 | getlogin | Stub | "root" |
| 53 | sigaltstack | Stub | accepted, always reported disabled; handlers use the current stack |
| 60 | umask | Stub | always 022; modes are not stored |
| 81, 82, 207 | getpgrp, setpgid, getpgid | Implemented | |
| 147, 310 | setsid, getsid | Partial | a session is the process group |
| 93, 522 | select, pselect | Partial | exception sets come back empty; the pselect signal mask is ignored |
| 209, 545 | poll, ppoll | Partial | POLLIN, POLLOUT, POLLHUP, POLLNVAL; the ppoll signal mask is ignored |
| 362, 560 | kqueue, kevent | Partial | EVFILT_READ, WRITE, PROC (exit), TIMER, USER; 85 events per queue |
| 116, 234 | gettimeofday, clock_getres | Partial | see 232 |
| 240, 244 | nanosleep, clock_nanosleep | Partial | remaining time is not written |
| 194 | getrlimit | Stub | descriptors and stack real, the rest unlimited |
| 432 | thr_self | Implemented | |
| 475, 476 | pread, pwrite | Implemented | |
| 487 | cpuset_getaffinity | Stub | one CPU |
| 504 | posix_openpt | Implemented | 4 pseudo-terminals |
| 58 | readlink | Stub | EINVAL: there are no symlinks |
| 59 | execve | Partial | static and dynamic ELF, 64 KiB of arguments; the kernel does not run `#!` files |
| 73 | munmap | Implemented | |
| 74 | mprotect | Partial | write+execute together is refused with EACCES |
| 75 | madvise | Stub | accepted, ignored |
| 92 | fcntl | Partial | F_DUPFD(_CLOEXEC), F_GETFD/SETFD, F_GETFL/SETFL; no locks |
| 165 | sysarch | Partial | AMD64_SET_FSBASE, AMD64_SET_TLSBASE |
| 191, 192, 513 | pathconf, fpathconf, lpathconf | Stub | EINVAL |
| 202 | __sysctl | Partial | ostype, osrelease, version, hostname, osreldate, machine, machine_arch, ncpu, pagesize |
| 232 | clock_gettime | Partial | calibrated TSC; real-time clocks add the date from UEFI, if there is one |
| 326 | __getcwd | Implemented | |
| 340, 341 | sigprocmask, sigsuspend | Implemented | signals 1–32 |
| 416, 417 | sigaction, sigreturn | Partial | signals 1–32, `SA_SIGINFO` frames, EINTR or `SA_RESTART` |
| 477 | mmap | Partial | anonymous (private or shared), guard, fixed, private file with copy-on-write, shared file; address hints are ignored |
| 478 | lseek | Implemented | SET, CUR, END |
| 542 | pipe2 | Partial | `O_CLOEXEC` |
| 551, 552 | fstat, fstatat | Partial | type, size, inode, modification time; owners 0, one link, mode always 755 |
| 554 | getdirentries | Implemented | |
| 563 | getrandom | Stub | xorshift seeded from the TSC. **Not cryptographic** |
| 421 | getcontext | Implemented | |
| 570 | __sysctlbyname | Partial | `kern.devname`, `hw.ncpu`, `kern.smp.cpus`, `hw.physmem`, `hw.realmem` |
| 569 | copy_file_range | Stub | EINVAL: callers fall back to read/write |

`uname(3)` works through `__sysctl`; `getcwd(3)` through `__getcwd`; FreeBSD 15 has no separate `uname` call.

ENOSYS seen while running the programs below (none stopped them): 592 exterrctl, and the Capsicum calls 516, 533, 534, 536. `tests/abi.c` calls 700 on purpose.

## Loader and process start-up

| Feature | Status | Notes |
|---|---|---|
| Static `ET_EXEC` | Implemented | lazy BSS, read-only pages shared with the boot image |
| W^X | Implemented | a segment that is writable and executable is refused |
| argc/argv/envp/auxv, `rdi`, stack alignment | Implemented | |
| Thread-local storage | Implemented | libc sets it through `sysarch` |
| x87/SSE state | Implemented | FXSAVE per process; AVX is not enabled |
| Dynamic executables: `ET_DYN`, `PT_INTERP`, `AT_BASE`/`AT_PHDR`/`AT_ENTRY` | Implemented | the unmodified `ld-elf.so.1` and `libc.so.7` do the linking; load addresses are fixed (no ASLR) |
| Threads: `thr_new`, `thr_exit`, `thr_self`, `thr_kill`, `thr_kill2`, `thr_suspend`, `thr_wake`, `_umtx_op`, `sched_yield` | Partial | the release's `libthr`: mutexes, condition variables, rwlocks, semaphores, barriers, TLS, time-outs. Not: robust mutexes of dead threads, priority protocols, process-shared `UMTX_OP_SHM`. Priorities, names and affinity are accepted and ignored |

## File system

| Feature | Status |
|---|---|
| boot image, read-only; other files and directories in RAM | Implemented |
| ext2 at `/data` (see DECISIONS 34) on virtio-blk, NVMe or USB storage | Implemented |
| Terminals: line editing, echo, `^C`/`^\`/`^D`, raw mode; `/dev/tty`, `/dev/ptmx`, `/dev/pts/1`–`4` | Implemented |
| `/dev/fb0`: `FBGET`, `mmap` with `MAP_SHARED` | Implemented |
| `/dev/audio0`: 48 kHz stereo playback, mixing, recording of the mix, volume and routing | Implemented (native ABI; no OSS `/dev/dsp`) |
| `/dev/dri/card0`, `renderD128`: `VERSION`, `GET_CAP`, `GEM_CLOSE`, PRIME import and export, `CREATE_DUMB`, `MAP_DUMB`, `DESTROY_DUMB`, `GETRESOURCES`, `GETCONNECTOR`, `GETENCODER`, `GETCRTC`, `SETCRTC`, `ADDFB`, `ADDFB2` (XR24, AR24, linear), `RMFB`, `PAGE_FLIP` with events, `DIRTYFB`, master | Implemented |
| DRM: `GET_UNIQUE`, `GETPLANERESOURCES`, `OBJ_GETPROPERTIES`, `AUTH_MAGIC` | Stub: empty lists, everyone is trusted |
| DRM: atomic mode setting, planes, cursors, gamma, `WAIT_VBLANK`, sync objects | refused (EINVAL, cursors ENXIO) |
| DRM, own numbers: `GPU_STATE`, `GPU_CHECK`, `GPU_START` | Implemented; `GPU_START` has only run against a software model of the card |
| amdgpu ioctls (`DRM_AMDGPU_*`) | Not implemented (EINVAL): no OpenGL or Vulkan on the GPU |
| `/dev/input0`: 8-byte events from USB HID and virtio-input | Implemented |
| `/dev/console`, `/dev/null`, `/dev/zero`, `/dev/random`, `/dev/urandom` (not cryptographic) | Implemented |
| links, permissions, owners, setting times | ENOSYS or ignored |

## Limits

One CPU, 250 Hz preemption. RAM up to 512 GiB (tested to 16 GiB). 32 processes, 32 descriptors each, 128 open files, 1024 file nodes in memory, 57-byte names, 1 MiB stacks. `stdout` and `stderr` both go to the serial console.

## Programs run by `scripts/smoke.sh`

| Program | Origin | Result |
|---|---|---|
| `/usr/sbin/nologin` (static) | **untouched** 15.0 release binary | status 1, as on FreeBSD |
| `/usr/bin/env`, `/bin/ls`, `/bin/sh`, `/bin/pwd`, `/bin/cat` (dynamic) | **untouched** 15.0 release binaries with the release's `ld-elf.so.1` and libraries | pass |
| `echo`, `ls`, `cat`, `pwd`, `uname`, `sh` (static) | unmodified 15.0 sources linked with the official 15.0 `libc.a`; `sh` without line editing | pass: pipes, redirection, traps, subshells, background jobs |
| `abi`, `dyn` | `tests/abi.c` (92 checks), `tests/dyn.c` (29 checks, dynamic) | 0 failed |
| `thr` | `tests/thr.c`, pthreads on the release's `libthr` (446 checks) | 0 failed |
| `gl` with Mesa 25.2.8 and libdrm 2.4.125 | unmodified sources, cross-built by `scripts/mesa.sh`; `tests/gl.c` | pass: EGL on GBM, OpenGL ES 3.1 with softpipe |
| `sh`, `echo`, `cat`, … (native) | `user/bin`, built by `x86_64-unknown-sanguinalis-cc` | pass, in both kernels |
