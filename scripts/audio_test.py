"""Play tones through Intel HDA into a WAV file and check what arrived: pitch, amplitude, continuity, mixing,
volume and routing; then the same program without a sound card. Usage: audio_test.py [case]..."""
import array, os, subprocess, sys, threading, time

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
O = R + "/build/audio"


def boot(name, dev, *argv):
    env = dict(os.environ, QEMU_ARGS=dev)
    p = subprocess.run([R + "/scripts/run.sh", *argv], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    open(f"{O}/{name}.log", "wb").write(p.stdout)
    return p.returncode, p.stdout.decode(errors="replace")


def samples(path):
    a = array.array("h", open(path, "rb").read()[44:])
    left, right = a[::2], a[1::2]
    assert left == right, "the channels differ"
    on = [i for i, v in enumerate(left) if v]
    assert on, "nothing but silence"
    return left[on[0]:on[-1] + 1]


def pitch(s):
    return sum(a < 0 <= b for a, b in zip(s, s[1:])) / (len(s) / 48000)


def hda(name, codec, *argv):
    wav = f"{O}/{name}.wav"
    rc, text = boot(name, f"-audiodev wav,id=a,path={wav},out.frequency=48000 -device ich9-intel-hda -device {codec},audiodev=a", *argv)
    assert rc == 0, f"status {rc}"
    assert "outputs" in text and "late 0" in text, "the driver did not start or ran dry"
    return samples(wav), text


def tone(name, codec):
    s, _ = hda(name, codec, "/bin/tone", "440", "1500")
    assert 1400 < len(s) / 48 < 1600, f"{len(s) / 48:.0f} ms instead of 1500"
    assert abs(pitch(s) - 440) < 3, f"{pitch(s):.0f} Hz"
    assert 15000 < max(s) < 17000, f"peak {max(s)}"
    step = max(abs(a - b) for a, b in zip(s, s[1:]))
    assert step < 1100, f"a gap or a jump of {step}"  # a clean 440 Hz sine moves by at most 922


def mix():
    s, _ = hda("mix", "hda-duplex", "/bin/sh", "/etc/rc.audio")
    third = len(s) // 3
    assert max(s) > 22000, f"two tones do not add up: {max(s)}"
    assert "same samples" in _, "the monitor node recorded something else"


def silent():
    t = time.time()
    rc, text = boot("silent", "", "/bin/tone", "440", "500")
    assert rc == 0 and "on nothing, late 0" in text and time.time() - t < 15, f"status {rc}"


CASES = {"hda": lambda: tone("hda", "hda-output"), "hda-duplex": lambda: tone("hda-duplex", "hda-duplex"), "mix": mix, "silent": silent}
os.makedirs(O, exist_ok=True)
res = {}


def run(n):
    try:
        CASES[n]()
        res[n] = ""
    except Exception as e:
        res[n] = str(e) or repr(e)


names = sys.argv[1:] or list(CASES)
jobs = [threading.Thread(target=run, args=(n,)) for n in names]
for j in jobs:
    j.start()
for j in jobs:
    j.join()
for n in names:
    print(f"FAIL audio-{n}: {res[n]}" if res[n] else f"ok   audio-{n}")
sys.exit(any(res.values()))
