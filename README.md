# sanguinalis

A small freestanding x86-64 kernel written in [Blood](https://github.com/anomalyco/blood) that runs static FreeBSD 15.0/amd64 programs under QEMU. It is a proof of concept, not a secure or complete operating system.

```sh
scripts/setup.sh    # once: toolchain, QEMU and FreeBSD files into .toolchain/ (needs clang, lld, llvm, git, curl, python3, apt-get)
scripts/test.sh     # host-side check and tests
scripts/build.sh    # build/kernel.elf
scripts/image.sh    # build/ramfs.img
scripts/run.sh /bin/ls -la /
scripts/smoke.sh    # boot every test case and check the results
```

`kernel/` is the kernel (`boot.S` holds all assembly), `rootfs/` and `tests/` feed the boot image. See [COMPAT_MATRIX.md](COMPAT_MATRIX.md), [DECISIONS.md](DECISIONS.md), [BLOCKERS.md](BLOCKERS.md) and [AGENT_STATE.md](AGENT_STATE.md).

## License

[BSD 2-Clause](LICENSE). It covers this repository only; what `scripts/setup.sh` downloads (Blood, QEMU, FreeBSD) keeps its own licenses.
