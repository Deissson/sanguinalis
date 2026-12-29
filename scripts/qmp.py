"""Drive a QEMU machine from tests: a few lines of QMP."""
import json, socket, time


class Qmp:
    def __init__(self, path, limit=10):
        self.s = socket.socket(socket.AF_UNIX)
        end = time.time() + limit
        while True:
            try:
                self.s.connect(path)
                break
            except OSError:
                if time.time() > end:
                    raise
                time.sleep(0.05)
        self.f = self.s.makefile("r")
        self.f.readline()
        self("qmp_capabilities")

    def __call__(self, cmd, **args):
        self.s.sendall(json.dumps({"execute": cmd, "arguments": args}).encode() + b"\n")
        while True:
            r = json.loads(self.f.readline())
            if "error" in r:
                raise RuntimeError(r["error"])
            if "return" in r:
                return r["return"]

    def send(self, *events):
        self("input-send-event", events=list(events))
        time.sleep(0.02)

    def key(self, *codes):
        """Press the keys in order, release them in reverse."""
        for down in (True, False):
            for c in codes if down else reversed(codes):
                self.send({"type": "key", "data": {"down": down, "key": {"type": "qcode", "data": c}}})

    def button(self, name, down):
        self.send({"type": "btn", "data": {"down": down, "button": name}})

    def move(self, kind, x, y):
        """kind: "rel" steps or "abs" 0..32767"""
        self.send(*({"type": kind, "data": {"axis": a, "value": v}} for a, v in (("x", x), ("y", y))))


def wait_for(path, text, limit=20, proc=None):
    """Wait for `text` in a log; give up when `proc`, the machine writing it, has ended."""
    end = time.time() + limit
    while time.time() < end:
        try:
            if text in open(path, "rb").read():
                return True
        except OSError:
            pass
        if proc and proc.poll() is not None:
            return text in open(path, "rb").read()
        time.sleep(0.05)
    return False
