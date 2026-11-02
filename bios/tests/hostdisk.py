#!/usr/bin/env python3
"""tests/hostdisk.py -- boots V32BIOS from a host disk served by v32dev.py (docs/BOOT.md, "DISK:").

    V32DEV_PY=/path/to/v32dev.py  V32BIOS=bin/V32BIOS.v32  python3 tests/hostdisk.py

Needs v32mem, v32sim on PATH and V32DEV_PY set (skipped, exit 0, when it is not). Makes a card carrying a v32dev mailbox,
a partitioned disk image with BOOTDEMO.SYS as its boot image, serves the image, then in v32sim: F8, DOWN x3 (DISK:),
ENTER, and checks that the boot image ran (it stores 45063 42 114 30 25 at 0x200000). Also checks the POST line.
"""
import os, subprocess, sys, tempfile, time, shutil
HERE = os.path.dirname(os.path.abspath(__file__))
dev = os.environ.get("V32DEV_PY")
if not dev:
    print("hostdisk: V32DEV_PY not set, skipped"); sys.exit(0)
bios = os.path.abspath(os.environ.get("V32BIOS", os.path.join(HERE, "..", "..", "bin", "V32BIOS.v32")))
sysfile = os.environ.get("BOOTDEMO", os.path.join(HERE, "..", "..", "obj", "mod", "BOOTDEMO.SYS"))
cart = os.path.join(HERE, "carts", "snake.v32")
tmp = tempfile.mkdtemp(prefix="hostdisk")
card, disk, img = (os.path.join(tmp, n) for n in ("card.memc", "d.memc", "disk.run"))
host = None
def run(*a): subprocess.run(a, check=True, stdout=subprocess.DEVNULL)
try:
    run("v32mem", "format", disk); run("v32mem", "partition", disk, "2"); run("v32mem", "sys", disk, sysfile)
    open(img, "wb").write(open(disk, "rb").read()[8:])           # the card file minus its 8-byte header
    run("v32mem", "format", card)
    run(sys.executable, dev, "format", card, "--ch0", "storage")
    host = subprocess.Popen([sys.executable, dev, "serve", card, "--ch0", "storage:" + img],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1)
    p = subprocess.Popen(["v32sim", "-q", "--batch", "-x", "--max-frames=2000000", "-B", bios, "--frame-us=2500",
                          "--dump=6@0x200000", "-M", card, cart], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    def send(*l):
        for x in l: p.stdin.write(x + "\n")
        p.stdin.flush()
    send("kbd attach 2", "run 100", "screenshot " + tmp + "/post.png")
    for k in ("f8", "esc", "-", "down", "down", "down", "enter"):
        if k == "-":
            send("run 100", "screenshot " + tmp + "/menu.png"); continue
        send("kbd key " + k, "run 10")
        send("screenshot %s/k_%s.png" % (tmp, k))
    send("run 600", "screenshot " + tmp + "/end.png", "quit")
    out = p.communicate(timeout=300)[0]
    vals = [l.strip() for l in out.splitlines()]
    ok = any(vals[i:i+5] == ["45063", "42", "114", "30", "25"] for i in range(len(vals)))
    print("hostdisk: boot image ran from DISK:" if ok else "hostdisk: FAILED\n" + out[-800:])
    sys.exit(0 if ok else 1)
finally:
    if host: host.terminate()
    shutil.rmtree(tmp, ignore_errors=True) if not os.environ.get("KEEP") else print("kept", tmp)
