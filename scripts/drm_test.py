"""Programs that draw through /dev/dri, checked by what they leave on the screen.
kms: a native program with dumb buffers in the native kernel, mode set and page flips.
gpu: the AMD driver in a machine with an AMD card it must refuse (QEMU's Rage 128): it stays out of the way, and accepts AMD's real firmware files.
mesa: tests/gl.c, a FreeBSD program using unmodified Mesa (GBM, EGL, OpenGL ES) from scripts/mesa.sh on the data disk;
leaves build/mesa_test.ppm. Usage: drm_test.py [case]..."""
import os, re, subprocess, sys, threading

sys.path.insert(0, os.path.dirname(__file__))
from qmp import Qmp, wait_for

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
O = R + "/build/drm"


def boot(name, compat, cmd, text, extra="", mem="256"):
    """Run `cmd`; when `text` appears take a screenshot. Returns (error, log, width, height, pixel function)."""
    sock, log, ppm = f"{O}/{name}.sock", f"{O}/{name}.log", f"{O}/{name}.ppm"
    for f in (sock, log, ppm):
        if os.path.exists(f):
            os.unlink(f)
    env = dict(os.environ, SANGUINALIS_COMPAT_FREEBSD=compat, MEM=mem, LIMIT="58", QEMU_ARGS=f"-qmp unix:{sock},server=on,wait=off {extra}")
    with open(log, "wb") as out:
        p = subprocess.Popen([R + "/scripts/run.sh", *cmd], env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
        q = Qmp(sock)
        shown = wait_for(log, text, 55, p)
        if shown:
            q("screendump", filename=ppm)
        rc = p.wait()
    t = open(log).read().replace("\r", "")
    if not shown or rc != 0:
        return f"status {rc}: " + " | ".join(t.strip().split("\n")[-4:]), t, 0, 0, None
    d = open(ppm, "rb").read()
    w, h = map(int, d.split(b"\n", 3)[1].split())
    d = d[-w * h * 3:]
    return "", t, w, h, lambda x, y: tuple(d[(int(h * y) * w + int(w * x)) * 3:][:3])


def near(c, want):
    return all(abs(a - b) < 4 for a, b in zip(c, want))


def kms():
    err, t, w, h, px = boot("kms", "0", ["/bin/kms", "2", "2"], b"on screen")
    if err:
        return err
    if (w, h) != (1280, 720) or "11 flips" not in t:
        return f"{w}x{h}: {t[-200:]}"
    for x, y in ((.1, .1), (.5, .5), (.9, .3)):
        if not near(px(x, y), (x * 255, y * 255, 64)):
            return f"screen at {x},{y} is {px(x, y)}"
    return "" if px(0, 0) == (255, 255, 255) == px(.9999, .9999) else "no frame"


def gpu():
    fw = os.path.exists(R + "/.toolchain/fw/navi22/LICENSE")
    disk = O + "/gpu.img"
    subprocess.run([R + "/scripts/data.sh", disk, "8", *(["firmware"] if fw else [])], check=True)
    env = dict(os.environ, SANGUINALIS_COMPAT_FREEBSD="0", LIMIT="30", QEMU_ARGS=f"-drive if=none,id=d,format=raw,file={disk} -device virtio-blk-pci,drive=d -device ati-vga,romfile=")
    p = subprocess.run([R + "/scripts/run.sh", "/bin/sh", "/etc/rc.gpu"], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    t = p.stdout.decode(errors="replace").replace("\r", "")
    want = ["gpu: firmware ok, 21 pieces, 1955912 bytes" if fw else "gpu: firmware in /data/firmware/amdgpu: not found", "gpu: state: no usable AMD card", "gpu: start: no usable AMD card", "done"]
    miss = [w for w in want if w not in t]
    return f"missing {miss}: {t[-300:]}" if miss or p.returncode else "" if fw else "skip"


def mesa():
    if not os.path.exists(R + "/.toolchain/mesa/root/data/mesa/bin/gl"):
        return "skip"
    disk = O + "/data.img"
    subprocess.run([R + "/scripts/data.sh", disk, "64", "mesa"], check=True)
    err, t, w, h, px = boot("mesa", "1", ["/data/mesa/bin/gl", "4", "2"], b"picture on screen",
                            f"-drive if=none,id=d,format=raw,file={disk} -device virtio-blk-pci,drive=d", "384")
    if err:
        return err
    if "gl: renderer softpipe" not in t or "3 flips" not in t or t.count(" good") != 3:
        return t[-300:]
    open(R + "/build/mesa_test.ppm", "wb").write(open(O + "/mesa.ppm", "rb").read())
    # background, grey triangle, and near the corners: red on top, green left, blue right
    if not near(px(.98, .98), (25, 25, 51)) or not near(px(.08, .15), (76, 76, 76)):
        return "wrong background"
    for x, y, c in (.5, .13, 0), (.13, .88, 1), (.87, .88, 2):
        if px(x, y)[c] < 220 or max(px(x, y)[:c] + px(x, y)[c + 1:]) > 40:
            return f"screen at {x},{y} is {px(x, y)}"
    return ""


CASES = {"kms": kms, "gpu": gpu, "mesa": mesa}
os.makedirs(O, exist_ok=True)
names, res = sys.argv[1:] or list(CASES), {}
ts = [threading.Thread(target=lambda n=n: res.__setitem__(n, CASES[n]())) for n in names]
[t.start() for t in ts]
[t.join() for t in ts]
for n in names:
    why = res.get(n, "the test itself failed")
    print(f"skip drm-{n}: run scripts/{'mesa' if n == 'mesa' else 'firmware'}.sh first" if why == "skip" else f"FAIL drm-{n}: {why}" if why else f"ok   drm-{n}")
sys.exit(any(res.get(n, 1) not in ("", "skip") for n in names))
