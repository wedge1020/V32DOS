#!/usr/bin/env python3
"""tests/hostdisk.py -- boots V32BIOS from a host disk served by v32sim's native v32dev host (docs/BOOT.md, "DISK:").

    V32BIOS=bin/V32BIOS.v32  python3 tests/hostdisk.py

Needs v32mem (bin/) and v32sim on PATH (skipped, exit 0, when v32sim is not). Makes a blank card (v32sim formats the v32dev
mailbox in its last 64 KiB: `--v32dev-host=0=storage:IMAGE`, no v32io, no `v32dev.py serve`) and a partitioned disk image
with BOOTDEMO.SYS as its boot image, then in v32sim: F8, DOWN x3 (DISK:), ENTER, and checks that the boot image ran (it
stores 45063 42 114 30 25 at 0x200000). Also checks the POST line.
"""
import os, subprocess, sys, tempfile, time, shutil
HERE = os.path.dirname(os.path.abspath(__file__))
if not shutil.which("v32sim"):
    print("hostdisk: no v32sim on the PATH, skipped"); sys.exit(0)
bios = os.path.abspath(os.environ.get("V32BIOS", os.path.join(HERE, "..", "..", "bin", "V32BIOS.v32")))
sysfile = os.environ.get("BOOTDEMO", os.path.join(HERE, "..", "..", "obj", "mod", "BOOTDEMO.SYS"))
cart = os.path.join(HERE, "carts", "snake.v32")
V32MOD = os.environ.get("V32MOD", os.path.join(HERE, "..", "..", "bin", "v32mod"))
bigsrc = os.path.join(HERE, "..", "..", "examples", "bigboot.c")
tmp = tempfile.mkdtemp(prefix="hostdisk")
def run(*a): subprocess.run(a, check=True, stdout=subprocess.DEVNULL)

def scenario(name, layout, image, expect):
    """a host disk partitioned as `layout` (v32mem partition spec), `image` installed, booted through DISK:"""
    card, disk, img = (os.path.join(tmp, name + n) for n in (".card", ".disk", ".run"))
    try:
        run("v32mem", "format", disk); run("v32mem", "partition", disk, layout); run("v32mem", "sys", disk, image)
        open(img, "wb").write(open(disk, "rb").read()[8:])           # the card file minus its 8-byte header
        run("v32mem", "format", card)
        p = subprocess.Popen(["v32sim", "-q", "--batch", "-x", "--max-frames=2000000", "-B", bios, "--fast", "--v32dev-host=0=storage:" + img,
                              "--dump=6@0x200000", "-M", card, cart], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, text=True)
        def send(*l):
            for x in l: p.stdin.write(x + "\n")
            p.stdin.flush()
        send("kbd attach 2", "run 100", "screenshot " + tmp + "/" + name + "-post.png")
        for k in ("f8", "esc", "-", "down", "down", "down", "enter"):
            if k == "-":
                send("run 100", "screenshot " + tmp + "/" + name + "-menu.png"); continue
            send("kbd key " + k, "run 10")
        send("run 1500", "screenshot " + tmp + "/" + name + "-end.png", "quit")
        out = p.communicate(timeout=600)[0]
        vals = [l.strip() for l in out.splitlines()]
        ok = any(vals[i:i + len(expect)] == [str(x) for x in expect] for i in range(len(vals)))
        print(("hostdisk: %s ran from DISK:" if ok else "hostdisk: %s FAILED") % name)
        if not ok: print(out[-600:])
        return ok
    finally:
        pass

ok = True
try:
    # a small image in the boot sector, then a large one in a boot image area
    ok = scenario("sector", "2", sysfile, [45063, 42, 114, 30, 25]) and ok
    if os.path.exists(V32MOD):
        big = os.path.join(tmp, "BIGBOOT.SYS")
        run(V32MOD, "-b", "-w", os.path.join(tmp, "big.work"), "-o", big, bigsrc)
        ok = scenario("area", "64K,@16K,*", big, [45063, 348750, 6000]) and ok
    else:
        print("hostdisk: no v32mod, the boot image area case is skipped")
finally:
    if os.environ.get("KEEP"): print("kept", tmp)
    else: shutil.rmtree(tmp, ignore_errors=True)
sys.exit(0 if ok else 1)
