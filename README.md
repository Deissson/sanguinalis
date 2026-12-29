# sanguinalis

A small freestanding x86-64 kernel written in [Blood](https://github.com/anomalyco/blood) with its own small native ABI and userland. An optional build flag adds FreeBSD 15.0/amd64 programs. It is a proof of concept, not a secure or complete operating system.

```sh
scripts/setup.sh    # once: toolchain, QEMU and FreeBSD files into .toolchain/ (needs clang, lld, llvm, git, curl, python3, apt-get)
scripts/test.sh     # host-side check and tests
scripts/all.sh      # native sysroot and userland, then both kernels and boot images
scripts/run.sh /bin/sh                                                        # native shell on the serial console
SANGUINALIS_COMPAT_FREEBSD=1 scripts/run.sh /compat/freebsd/bin/ls -la /      # a FreeBSD program
scripts/smoke.sh    # boot every test case and check the results
```

`kernel/` is the kernel (`boot.S` holds all assembly), `rootfs/` and `tests/` feed the boot image. See [COMPAT_MATRIX.md](COMPAT_MATRIX.md), [DECISIONS.md](DECISIONS.md), [BLOCKERS.md](BLOCKERS.md) and [AGENT_STATE.md](AGENT_STATE.md).

## License

[BSD 2-Clause](LICENSE). It covers this repository only; what `scripts/setup.sh` downloads (Blood, QEMU, FreeBSD) keeps its own licenses.
