"""Drive the desktop with synthetic mouse and keyboard events and read the result back from the screen, by comparing
character cells with the font. Case "uefi" boots through OVMF and Limine and uses the GOP framebuffer, "direct" sets
the mode itself. The final screen of the first case is left in build/desktop_test.ppm. Usage: gui_test.py [case]..."""
import os, subprocess, sys, threading, time

sys.path.insert(0, os.path.dirname(__file__))
from qmp import Qmp, wait_for

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
O = R + "/build/gui"
W, H = 1280, 800
FONT = {}
for line in open(R + "/assets/spleen-8x16.hex"):
    if line[0] != "#":
        c, b = line.strip().split(":")
        FONT.setdefault(bytes.fromhex(b), chr(int(c, 16)))
KEYS = {" ": "spc", "-": "minus", "/": "slash", ".": "dot", "\n": "ret", ";": "semicolon"}
CASES = {"uefi": {"UEFI": "1"}, "direct": {}}


class Screen:
    def __init__(self, path):
        d = open(path, "rb").read()
        assert d.startswith(b"P6\n%d %d\n255\n" % (W, H)), "unexpected screen size"
        self.d = d[-W * H * 3:]

    def px(self, x, y):
        i = (y * W + x) * 3
        return self.d[i] << 16 | self.d[i + 1] << 8 | self.d[i + 2]

    def text(self, x, y, n):
        """`n` characters whose first cell starts at (x, y); whatever differs clearly from a cell's corner is ink."""
        s = ""
        for c in range(n):
            bg = self.px(x + c * 8, y)
            ink = lambda v: sum(abs((v >> k & 255) - (bg >> k & 255)) for k in (0, 8, 16)) > 60
            s += FONT.get(bytes(sum(ink(self.px(x + c * 8 + i, y + j)) << (7 - i) for i in range(8)) for j in range(16)), "?")
        return s.rstrip()


def run(name):
    sock, log, disk = f"{O}/{name}.sock", f"{O}/{name}.log", f"{O}/{name}.img"
    for f in (sock, log):
        if os.path.exists(f):
            os.unlink(f)
    with open(disk, "wb") as f:
        f.truncate(16 << 20)
    env = dict(os.environ, PATH=os.environ["PATH"] + ":/sbin:/usr/sbin")
    subprocess.run(["mkfs.ext2", "-q", "-F", "-b", "4096", "-I", "256", "-O", "none,filetype,sparse_super", "-L", "sanguinalis", disk], check=True, env=env)
    env.update(CASES[name], MEM="256", LIMIT="58", MACHINE="i8042=off", QEMU_ARGS=f"-qmp unix:{sock},server=on,wait=off -drive if=none,id=d,format=raw,file={disk} "
               "-device virtio-blk-pci,drive=d " + ("" if name == "uefi" else "-device qemu-xhci,id=boot ") +  # the UEFI boot stick brings the controller
               "-device usb-kbd,bus=boot.0 -device usb-tablet,bus=boot.0")
    p = subprocess.Popen([R + "/scripts/run.sh", "/bin/sh", "/etc/rc.desktop"], env=env, stdin=subprocess.DEVNULL, stdout=open(log, "wb"), stderr=subprocess.STDOUT)
    q = Qmp(sock)

    def screen():
        ppm = f"{O}/{name}.ppm"
        q("screendump", filename=ppm)
        return Screen(ppm)

    def expect(what, test, limit=10):
        """Wait until `test(screen)` holds."""
        end = time.time() + limit
        while True:
            s = screen()
            if test(s):
                return s
            assert time.time() < end, what
            time.sleep(0.2)

    def at(x, y):
        q.move("abs", (x * 32767 + W - 2) // (W - 1), (y * 32767 + H - 2) // (H - 1))

    def click(x, y):
        at(x, y)
        q.button("left", True)
        q.button("left", False)
        at(W - 20, 20)  # out of the way: the pointer covers text

    def type_(s):
        for c in s:
            q.key(*(["shift", "dot"] if c == ">" else [KEYS.get(c, c)]))

    def find(s, title):
        """Corner of the frontmost window if it is called `title`: only its title bar has the active colour."""
        bar = bytes((0x2C, 0x28, 0x33))
        for y in range(H - 60):
            if bar * 100 in s.d[y * W * 3:(y + 1) * W * 3]:
                x = s.d.index(bar * 8, (y + 9) * W * 3) // 3 % W
                return (x, y) if s.text(x + 12, y + 6, len(title)) == title else None

    try:
        assert wait_for(log, b"desktop: ready, 1280 x 800", 45), "the desktop did not start"
        s = expect("no dock", lambda s: s.text(422, 760, 8) == "Terminal" and s.text(630, 760, 7) == "Monitor")
        assert len({s.px(x, y) for x in range(0, W, 16) for y in range(0, H, 16)}) > 100, "the screen is blank"
        click(440, 768)
        s = expect("no terminal", lambda s: find(s, "Terminal"))
        x, y = find(s, "Terminal")
        expect("no prompt", lambda s: s.text(x + 8, y + 36, 3) == "/ $")
        type_("echo typed in the gui > /data/note.txt; cat /data/note.txt; cat /data/note.txt > /dev/console\n")
        expect("no output on the screen", lambda s: any(s.text(x + 8, y + 36 + r * 16, 20) == "typed in the gui" for r in range(1, 5)))
        assert wait_for(log, b"typed in the gui", 5), "the command did not run"
        type_("ls\n")  # directories are coloured
        expect("no colours", lambda s: any(s.text(x + 8, y + 36 + r * 16, 3) == "bin" and s.px(x + 8, y + 36 + r * 16 + 5) == 0x92BCE0 for r in range(1, 12)))
        type_("kms 0 1\n")  # another program takes the screen for a second, then the desktop comes back
        expect("no full-screen program", lambda s: s.px(0, 0) == s.px(W - 1, H - 1) == 0xFFFFFF and s.px(W // 2, H // 2) >> 16 in (127, 126))
        expect("the desktop did not return", lambda s: s.text(422, 760, 8) == "Terminal" and any(s.text(x + 8, y + 36 + r * 16, 11) == "kms: shared" for r in range(1, 24)))
        at(x + 200, y + 10)  # drag by the title bar
        q.button("left", True)
        for i in range(1, 6):
            at(x + 200 + i * 8, y + 10 + i * 20)
        q.button("left", False)
        expect("the window did not move", lambda s: find(s, "Terminal") == (x + 40, y + 100))
        click(560, 768)
        s = expect("no file manager", lambda s: find(s, "Files"))
        fx, fy = find(s, "Files")

        def row(s, r):
            return s.text(fx + 32, fy + 28 + 38 + r * 20, 8)

        r = next(r for r in range(8) if row(s, r) == "data")
        click(fx + 60, fy + 28 + 46 + r * 20)
        q.key("ret")
        s = expect("/data did not open", lambda s: s.text(fx + 12, fy + 36, 5) == "/data" and "note.txt" in [row(s, r) for r in range(4)])
        r = next(r for r in range(4) if row(s, r) == "note.txt")
        click(fx + 60, fy + 28 + 46 + r * 20)
        expect("no preview", lambda s: s.text(fx + 288 + 12, fy + 28 + 42, 16) == "typed in the gui")
        click(640, 768)
        s = expect("no monitor", lambda s: find(s, "System monitor"))
        sx, sy = find(s, "System monitor")
        assert s.text(sx + 16, sy + 28 + 106, 6) == "Memory", "no memory line"
        click(sx + 60, sy + 28 + 360)
        expect("mute did not work", lambda s: s.text(sx + 16, sy + 28 + 280, 21) == "Volume    100%, muted")
        s = screen()
        if name == (sys.argv[1:] or ["uefi"])[0]:
            open(R + "/build/desktop_test.ppm", "wb").write(open(f"{O}/{name}.ppm", "rb").read())
        click(sx + 380 - 15, sy + 14)
        expect("the window did not close", lambda s: not find(s, "System monitor"))
        click(872, 768)
        s = expect("no power window", lambda s: find(s, "Power"))
        px, py = find(s, "Power")
        try:
            click(px + 80, py + 28 + 86)
        except (OSError, ValueError):
            pass  # the machine is off before QEMU has answered
        rc = p.wait()
        assert rc == 0, f"status {rc}"
        fsck = subprocess.run(["e2fsck", "-fn", disk], env=env, capture_output=True, text=True)
        assert fsck.returncode == 0, "e2fsck: " + fsck.stdout
        return ""
    except (AssertionError, StopIteration, OSError, ValueError) as e:
        return repr(e)
    finally:
        if p.poll() is None:
            try:
                q("quit")
            except (OSError, ValueError):
                pass
            p.wait()


os.makedirs(O, exist_ok=True)
names = sys.argv[1:] or list(CASES)
res = {}
jobs = [threading.Thread(target=lambda n=n: res.__setitem__(n, run(n))) for n in names]
for j in jobs:
    j.start()
for j in jobs:
    j.join()
for n in names:
    r = res.get(n, "crashed")
    print(f"FAIL gui-{n}: {r}" if r else f"ok   gui-{n}")
sys.exit(any(res.get(n, 1) for n in names))
