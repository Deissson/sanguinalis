"""Boot with each network card on QEMU's user-mode network and check DHCP, ping, DNS, and TCP in both directions
against servers in this script. Usage: net_test.py [virtio|realtek]...
"realtek" runs the r8169 driver on QEMU's RTL8139C+, whose descriptor rings are the same."""
import http.server, os, random, socket, subprocess, sys, threading, time, urllib.request

sys.path.insert(0, os.path.dirname(__file__))
from qmp import wait_for

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
O = R + "/build/net"
CARDS = {"virtio": "virtio-net-pci", "realtek": "rtl8139"}
BLOB = random.Random(1).randbytes(3_000_000)
NAME = "test.sanguinalis"


class Files(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = {"/blob": BLOB, "/box": open(R + "/build/user/box", "rb").read()}.get(self.path)
        self.send_response(200 if body else 404)
        self.end_headers()
        self.wfile.write(body or b"")

    def log_message(self, *a):
        pass


def dns(sock):
    """Answer every A query with 10.0.2.2, behind a CNAME record the client has to step over."""
    while True:
        q, peer = sock.recvfrom(512)
        end = q.index(0, 12) + 5
        sock.sendto(q[:2] + b"\x81\x80\0\1\0\2\0\0\0\0" + q[12:end] + b"\xc0\x0c\0\5\0\1\0\0\0\1\0\4\1x\xc0\x0c"
                    + b"\xc0\x0c\0\1\0\1\0\0\0\1\0\4\x0a\0\2\2", peer)


def run(card, port, have_dns):
    log = f"{O}/{card}.log"
    with socket.socket() as s:  # a free port to reach the guest's server through
        s.bind(("127.0.0.1", 0))
        fwd = s.getsockname()[1]
    script = f"""dhcp && ifconfig
ping -c 3 10.0.2.2
ping -c 1 127.0.0.1
fetch http://10.0.2.2:{port}/box /tmp/box && cmp /tmp/box /bin/ls && echo small file ok
fetch http://10.0.2.2:{port}/blob /data/blob && echo big file fetched
fetch http://10.0.2.2:{port}/nothing || echo 404 noticed
fetch http://10.0.2.2:1/ || echo refusal noticed
httpd 80 4 &
ifconfig 10.0.2.15 255.255.255.0 10.0.2.2 10.0.2.2
{f"host {NAME}" if have_dns else "echo no dns"}
wait
fetch http://127.0.0.1/ || echo server gone
poweroff
"""
    disk = f"{O}/{card}.img"
    with open(disk, "wb") as f:
        f.truncate(32 << 20)
    env = dict(os.environ, PATH=os.environ["PATH"] + ":/sbin:/usr/sbin")
    subprocess.run(["mkfs.ext2", "-q", "-F", "-b", "4096", "-I", "256", "-O", "none,filetype,sparse_super", "-L", "sanguinalis", disk], check=True, env=env)
    rc = f"{O}/{card}.rc"
    open(rc, "w").write(script)
    subprocess.run(["debugfs", "-w", "-R", f"write {rc} rc", disk], check=True, env=env, capture_output=True)
    env["QEMU_ARGS"] = (f"-drive if=none,id=d,format=raw,file={disk} -device virtio-blk-pci,drive=d -netdev user,id=n,hostfwd=tcp:127.0.0.1:{fwd}-:80 "
                        f"-device {CARDS[card]},netdev=n,romfile=")
    with open(log, "wb") as out:
        p = subprocess.Popen([R + "/scripts/run.sh", "/bin/sh", "/data/rc"], env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
        if not wait_for(log, b"httpd: ready", 25):
            p.wait()
            return "the server did not start"
        got = {}

        def get(i):
            got[i] = urllib.request.urlopen(f"http://127.0.0.1:{fwd}/data/blob", timeout=20).read() == BLOB

        try:
            jobs = [threading.Thread(target=get, args=(i,)) for i in range(3)]  # three at once
            for j in jobs:
                j.start()
            for j in jobs:
                j.join()
            try:
                urllib.request.urlopen(f"http://127.0.0.1:{fwd}/nope", timeout=10)
                got["404"] = False
            except urllib.error.HTTPError as e:
                got["404"] = e.code == 404
        except OSError as e:
            got["error"] = str(e)
        rc = p.wait()
    text = open(log, errors="replace").read().replace("\r", "")
    if rc or got != {0: True, 1: True, 2: True, "404": True}:
        return f"status {rc}, host side {got}"
    for w in ("address 10.0.2.15 netmask 255.255.255.0 gateway 10.0.2.2 dns 10.0.2.3", "3 sent, 3 received", "1 sent, 1 received", "small file ok",
              "big file fetched", "404 noticed", "connection refused", "refusal noticed", "server gone") + ((f"{NAME} has address 10.0.2.2",) if have_dns else ()):
        if w not in text:
            return f"missing {w!r}"
    return ""


os.makedirs(O, exist_ok=True)
web = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Files)
threading.Thread(target=web.serve_forever, daemon=True).start()
have_dns = True
try:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 53))
    threading.Thread(target=dns, args=(s,), daemon=True).start()
except OSError:
    have_dns = False  # needs the privileged port 53
names = sys.argv[1:] or list(CARDS)
res = {}
jobs = [threading.Thread(target=lambda n=n: res.__setitem__(n, run(n, web.server_port, have_dns))) for n in names]
for j in jobs:
    j.start()
for j in jobs:
    j.join()
for n in names:
    r = res.get(n, "crashed")
    print(f"FAIL net-{n}: {r}" if r else f"ok   net-{n}{'' if have_dns else ' (dns skipped: port 53 not available)'}")
sys.exit(any(res.get(n, 1) for n in names))
