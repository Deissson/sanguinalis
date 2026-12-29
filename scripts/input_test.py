"""Deliver synthetic key and pointer events through each kind of device and check what `events` prints.
QEMU's PS/2 controller is switched off, so nothing can arrive that way. Usage: input_test.py [case]..."""
import os, subprocess, sys, threading, time

sys.path.insert(0, os.path.dirname(__file__))
from qmp import Qmp, wait_for

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
O = R + "/build/input"
USB = "-device qemu-xhci,id=x "
CASES = {  # QEMU devices, kind of pointer
    "usb-mouse": (USB + "-device usb-kbd,bus=x.0 -device usb-mouse,bus=x.0", "rel"),
    "usb-tablet": (USB + "-device usb-kbd,bus=x.0 -device usb-tablet,bus=x.0", "abs"),
    "usb-hotplug": (USB, "abs"),
    "virtio-mouse": ("-device virtio-keyboard-pci -device virtio-mouse-pci", "rel"),
    "virtio-tablet": ("-device virtio-keyboard-pci -device virtio-tablet-pci", "abs"),
}
KEYS = ["key 4 1 0", "key 4 0 0", "key e1 1 0", "key 5 1 0", "key 5 0 0", "key e1 0 0", "key 28 1 0", "key 28 0 0"]
BTN = ["button 0 1 0", "button 0 0 0", "button 1 1 0", "button 1 0 0", "wheel 0 0 1"]


def run(name):
    dev, kind = CASES[name]
    log, sock = f"{O}/{name}.log", f"{O}/{name}.sock"
    for f in (log, sock):
        if os.path.exists(f):
            os.unlink(f)
    env = dict(os.environ, MACHINE="i8042=off", QEMU_ARGS=f"-qmp unix:{sock},server=on,wait=off {dev}")
    with open(log, "wb") as out:
        p = subprocess.Popen([R + "/scripts/run.sh", "/bin/events"], env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
        q = Qmp(sock)
        if not wait_for(log, b"events: ready"):
            p.wait()
            return "never became ready"
        if name == "usb-hotplug":
            for d in ("usb-kbd", "usb-tablet"):
                q("device_add", driver=d, bus="x.0", id=d)
            time.sleep(1)
        q.key("a")
        q.key("shift", "b")
        q.key("ret")
        for x, y in ((5, -3), (-120, 100)) if kind == "rel" else ((0, 0), (16384, 8192), (32767, 32767)):
            q.move(kind, x, y)
        for b in "left", "right", "wheel-up":
            q.button(b, True)
            q.button(b, False)
        if name == "usb-hotplug":  # out and in again
            q("device_del", id="usb-kbd")
            time.sleep(0.5)
            q("device_add", driver="usb-kbd", bus="x.0", id="again")
            time.sleep(1)
        try:
            q.key("esc")
        except (OSError, ValueError):
            pass  # the guest powers off on this key, sometimes before QEMU has answered; the log and status decide
        rc = p.wait()
    text = open(log).read().replace("\r", "").split("\n")
    want = KEYS + (["rel 0 5 -3", "rel 0 -120 100"] if kind == "rel" else ["abs 0 0 0", "abs 0 16384 8192", "abs 0 32767 32767"]) + BTN
    at = 0
    for w in want:  # in this order; a tablet repeats its position with every button report
        while at < len(text) and text[at] != w:
            at += 1
        if at == len(text):
            return f"missing {w!r}"
        at += 1
    return "" if rc == 0 else f"status {rc}"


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
    print(f"FAIL input-{n}: {r}" if r else f"ok   input-{n}")
sys.exit(any(res.get(n, 1) for n in names))
