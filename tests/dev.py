#!/usr/bin/env python3
"""tests/dev.py -- V32DEV.SYS and DISK: against the real host tool, in v32sim.

    V32DEV_PY=/path/to/v32io/tools/v32dev.py python3 tests/dev.py [CART [BIOS]]

v32sim plays the emulator's part of the v32dev mailbox (it keeps the last 16384 words of the memory card live) and
`v32dev.py serve` is the host, a separate process that reads and writes the card FILE. The run is paced at 2 ms a frame
so that the host (it polls every few ms) answers within a few frames. Unlike tests/run.sh this is driven from Python,
because the test has to act on the host between two commands: stop it, serve another image, start it again.

Steps: serve an empty host disk, boot, V32DEV (DISK: appears), FORMAT D:, copy files to it and back, SETUP's source
(/S:D:), swap the host's image for another one and see the prompt mount it again (no V32DEV command), and a host
that goes away mid-use. Exit status 0: all passed, 1: a check failed, 77: skipped (no v32dev.py).
"""
import os, re, shutil, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
V32DEV = os.environ.get("V32DEV_PY", "")
if not V32DEV or not os.path.exists(V32DEV):
    print("skip dev: set V32DEV_PY to v32io's tools/v32dev.py")
    sys.exit(77)
CART = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "bin/v32dos.v32")
BIOS = sys.argv[2] if len(sys.argv) > 2 else os.environ.get("V32DOS_BIOS") or shutil.which("StandardBios.v32")
FRAME_US = os.environ.get("DEV_FRAME_US", "2500")
W = tempfile.mkdtemp(prefix="v32dos-dev.")
card = os.path.join(W, "card.memc")
fails = []


def run(*a, **k):
    return subprocess.run(a, check=True, stdout=subprocess.DEVNULL, **k)


class Host:
    def __init__(self, image, extra=""):
        self.p = subprocess.Popen([sys.executable, V32DEV, "serve", card, "--ch0", "storage:" + image + extra],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def stop(self):
        self.p.terminate()
        self.p.wait()


class Sim:
    def __init__(self):
        sym = os.path.join(ROOT, "obj", os.path.basename(CART)[:-4] + ".asm.sym")
        dbg = os.path.join(ROOT, "obj", os.path.basename(CART)[:-4] + ".vbin.debug")
        self.err = open(os.path.join(W, "sim.err"), "w")
        self.p = subprocess.Popen(["v32sim", "-q", "--batch", "-x", "--max-frames=2000000", "-B", BIOS,
                                   "--frame-us=" + FRAME_US, "-M", card, "--symbol-file=" + sym,
                                   "--cart-c-debug=" + dbg, CART], stdin=subprocess.PIPE,
                                  stdout=subprocess.DEVNULL, stderr=self.err, text=True)
        self.n = 0
        self.send("break dos_print_prompt", "kbd attach 2", "continue", "run 30")

    def send(self, *lines):
        for l in lines:
            self.p.stdin.write(l + "\n")
        self.p.stdin.flush()

    def screen(self, timeout=60):
        self.n += 1
        fn = os.path.join(W, "scr%d.txt" % self.n)
        self.send("console " + fn)
        t0 = time.time()
        while time.time() - t0 < timeout:
            if os.path.exists(fn) and os.path.getsize(fn) > 0:
                time.sleep(0.05)
                return open(fn).read()
            time.sleep(0.05)
        raise RuntimeError("v32sim did not answer (see %s)" % self.err.name)

    def cmd(self, text, frames=8):
        """type a command and wait for the next prompt"""
        self.send('kbd type "%s\\n"' % text.replace("\\", "\\\\"), "continue", "run %d" % frames)
        return self.screen()

    def ask(self, text, frames=60):
        """type a command that asks something and does not come back to the prompt yet"""
        self.send('kbd type "%s\\n"' % text.replace("\\", "\\\\"), "run %d" % frames)
        return self.screen()

    def answer(self, text, frames=8):
        """answer it and wait for the prompt"""
        self.send('kbd type "%s\\n"' % text, "continue", "run %d" % frames)
        return self.screen()

    def idle(self, frames):
        self.send("run %d" % frames)
        return self.screen()

    def quit(self):
        try:
            self.send("quit")
            self.p.wait(10)
        except Exception:
            self.p.kill()


def check(name, screen, pattern):
    ok = re.search(pattern, screen, re.M) is not None
    print(("pass " if ok else "FAIL ") + name)
    if not ok:
        fails.append(name)
        print(screen)
    return ok


def files(v32dev_args=()):
    for f in sorted(os.listdir(os.path.join(HERE, "files"))):
        run(os.path.join(ROOT, "bin/v32mem"), "insert", card, os.path.join(HERE, "files", f), "\\" + f)


def main():
    # the card: a V32DFS volume with the test files, then the mailbox in its last 64 KiB (channel 0: storage)
    run(os.path.join(ROOT, "bin/v32mem"), "format", card)
    files()
    run(sys.executable, V32DEV, "format", card, "--ch0", "storage")
    img1 = os.path.join(W, "disk1.img")
    img2 = os.path.join(W, "disk2.img")
    host = Host(img1, ",create=1024")             # 1024 sectors: 128K words
    time.sleep(1.0)
    sim = Sim()
    try:
        s = sim.cmd("")                              # SETUP /P's question at boot, if any
        s = sim.cmd("v32dev", 120)
        check("V32DEV finds the host disk", s, r"channel 0 is DISK:")
        s = sim.cmd("d:", 40)
        s = sim.cmd("dir", 40)
        check("an empty host image is unformatted", s, r"not formatted|unformatted|blank")
        s = sim.ask("format d:", 60)
        check("FORMAT D: asks", s, r"\(Y/N\)\?")
        s = sim.answer("y", 400)
        s = sim.cmd("dir", 80)
        check("FORMAT D: makes a volume", s, r"Volume in DISK:")
        s = sim.cmd("copy mem:\\t.bas d:", 400)
        s = sim.cmd("dir", 80)
        check("COPY to DISK:", s, r"T\.BAS")
        s = sim.cmd("type d:\\t.bas", 200)
        check("TYPE from DISK:", s, r"\w")
        s = sim.cmd("md d:\\dos", 200)
        s = sim.cmd("copy c:\\dos\\echo.com d:\\dos", 600)
        s = sim.cmd("d:\\dos\\echo hello from the host disk", 300)
        check("a program runs from DISK:", s, r"^hello from the host disk$")
        # the host goes away mid-use: an error after a while, not a hang, and the shell stays usable
        host.stop()
        s = sim.cmd("copy mem:\\hello.asm d:", 1500)
        check("a host that is gone gives an error, not a hang", s, r"did not answer")
        s = sim.cmd("mem:", 40)
        check("the shell is alive", s, r"MEM:\\>")
        # ...and comes back (the same image): the prompt mounts DISK: again by itself
        host = Host(img1)
        time.sleep(1.5)
        s = sim.idle(300)
        s = sim.cmd("", 300)
        check("the prompt notices the host coming back", s, r"channel 0 is DISK:")
        s = sim.cmd("type d:\\t.bas", 300)
        check("DISK: works again", s, r"PRINT \"HI")
        # swap the host's image: the same size, another content (a blank one)
        host.stop()
        open(img2, "wb").write(b"\0" * os.path.getsize(img1))
        host = Host(img2)
        time.sleep(1.5)
        s = sim.idle(300)
        s = sim.cmd("", 300)
        check("the prompt notices the swapped image", s, r"channel 0 is DISK:")
        s = sim.cmd("dir d:", 80)
        check("...and the new image is blank", s, r"is blank")
        # the old image again, and SETUP installing from it (a device with \\DOS\\*.COM)
        host.stop()
        host = Host(img1)
        time.sleep(1.5)
        s = sim.idle(300)
        s = sim.cmd("", 300)
        check("the first image is back", s, r"channel 0 is DISK:")
        # a byte-addressed host disk: BYTEADDR ON /DISK, FORMAT D: /B, copy and read back, remount, then word again
        s = sim.cmd("byteaddr on /disk", 100)
        check("BYTEADDR serves DISK:", s, r"loaded for.* DISK:")
        s = sim.ask("format d: /b", 60)
        s = sim.answer("y", 600)
        check("FORMAT D: /B", s, r"Format complete \(byte-addressed")
        s = sim.cmd("copy mem:\\t.bas d:", 600)
        s = sim.cmd("type d:\\t.bas", 300)
        check("a byte-addressed DISK: reads back what was written", s, r"PRINT \"HI")
        s = sim.cmd("dir d:", 100)
        check("...and counts bytes", s, r"bytes")
        host.stop()
        host = Host(img1)
        time.sleep(1.5)
        s = sim.idle(300)
        s = sim.cmd("", 300)
        s = sim.cmd("type d:\\t.bas", 300)
        check("a byte-addressed DISK: is mounted again as it was", s, r"PRINT \"HI")
        s = sim.ask("format d: /w", 60)
        s = sim.answer("y", 600)
        check("FORMAT D: /W", s, r"Format complete \(word-addressed")
        s = sim.cmd("md d:\\dos", 300)
        s = sim.cmd("copy c:\\dos\\dir.com d:\\dos", 600)
        s = sim.cmd("setup /d /s:zz:", 300)
        check("SETUP /S: with a device that is not there", s, r"is not a device")
        s = sim.cmd("setup /d /s:mem:", 300)
        check("SETUP /S: with a device that has no install set", s, r"no V32DOS install set")
        s = sim.cmd("setup /d /f /s:d:", 6000)
        check("SETUP installs from DISK:", s, r"Install source: DISK:")
        s = sim.cmd("dir mem:\\dos", 300)
        check("...and copied the commands of D:\\DOS", s, r"DIR\.COM")
    finally:
        sim.quit()
        if host:
            host.stop()
    for f in fails:
        print("failed:", f)
    shutil.rmtree(W, ignore_errors=True)
    return 1 if fails else 0


sys.exit(main())
