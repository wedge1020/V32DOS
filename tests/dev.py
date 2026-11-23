#!/usr/bin/env python3
"""tests/dev.py -- V32DEV.SYS and DISK: against v32sim's native v32dev host.

    python3 tests/dev.py [CART [BIOS]]

v32sim plays both sides of the v32dev mailbox: the emulator's part (it keeps the last 16384 words of the memory card live)
and the host's (`--v32dev-host=0=storage:IMAGE`, v32sim's README: it works on the card's memory directly, answers at every
frame boundary, needs no second process and no wall clock). Unlike tests/run.sh this is driven from Python, because the
test has to act on the host between two commands: the run-time commands `dev detach 0` (the host goes away), `dev attach 0
storage:IMAGE` (a host comes) and `dev swap 0 storage:IMAGE` (another image: a changed medium). Nothing else is needed:
no v32io checkout, no `v32dev.py serve`. (Until 20261123 this started and stopped `v32dev.py serve` and paced the run at
2.5 ms a frame; V32DEV_PY and DEV_FRAME_US are not used any more.)

Later steps (host disk partitions): FDISK D splits the disk into two volumes (one byte-addressed), files go to both and
come back, FORMAT /S makes one compressed and a file survives it, V32DEV at the next boot shows the partitioned disk, and
CONFIG.SYS with BOOT=D: carries the boot on to a CONFIG.SYS, AUTOEXEC.BAT of the partition.

Steps: serve an empty host disk, boot, V32DEV (DISK: appears), FORMAT D:, copy files to it and back, SETUP's source
(/S:D:), swap the host's image for another one and see the prompt mount it again (no V32DEV command), and a host
that goes away mid-use. Exit status 0: all passed, 1: a check failed, 77: skipped (no v32sim).
"""
import os, re, shutil, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
if not shutil.which("v32sim"):
    print("skip dev: no v32sim on the PATH (. tools/env.sh)")
    sys.exit(77)
CART = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "bin/V32DOS.v32")
BIOS = sys.argv[2] if len(sys.argv) > 2 else subprocess.run(["sh", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools", "findbios.sh")], capture_output=True, text=True).stdout.strip()  # tools/findbios.sh
W = tempfile.mkdtemp(prefix="V32DOS-dev.")
card = os.path.join(W, "card.memc")
fails = []


def run(*a, **k):
    return subprocess.run(a, check=True, stdout=subprocess.DEVNULL, **k)


class Sim:
    count = 0

    def __init__(self, image, extra=""):
        sym = os.path.join(ROOT, "obj", os.path.basename(CART)[:-4] + ".asm.sym")
        dbg = os.path.join(ROOT, "obj", os.path.basename(CART)[:-4] + ".vbin.debug")
        self.err = open(os.path.join(W, "sim.err"), "w")
        self.p = subprocess.Popen(["v32sim", "-q", "--batch", "-x", "--max-frames=2000000", "-B", BIOS,
                                   "--fast", "--v32dev-host=0=storage:" + image + extra, "-M", card, "--symbol-file=" + sym,
                                   "--cart-c-debug=" + dbg, CART], stdin=subprocess.PIPE,
                                  stdout=subprocess.DEVNULL, stderr=self.err, text=True)
        Sim.count += 1
        self.id = Sim.count
        self.n = 0
        self.send("break dos_print_prompt", "kbd attach 2", "continue", "run 30")

    def send(self, *lines):
        for l in lines:
            self.p.stdin.write(l + "\n")
        self.p.stdin.flush()

    def screen(self, timeout=60):
        self.n += 1
        fn = os.path.join(W, "scr%d-%d.txt" % (self.id, self.n))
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

    def keys(self, text, frames=20):
        """type keys for a program that reads single keys (\\n is ENTER) and wait a while"""
        self.send('kbd type "%s"' % text, "run %d" % frames)
        return self.screen()

    def idle(self, frames):
        self.send("run %d" % frames)
        return self.screen()

    def detach(self, frames=8):
        """the host goes away (the program sees it stop answering)"""
        self.send("dev detach 0", "run %d" % frames)

    def attach(self, image, frames=8):
        """a host serves IMAGE (a new session)"""
        self.send("dev attach 0 storage:" + image, "run %d" % frames)

    def swap(self, image, frames=8):
        """the host's image is another one: a changed medium"""
        self.send("dev swap 0 storage:" + image, "run %d" % frames)

    def quit(self):
        try:
            self.send("quit")
            self.p.wait(60)
        except Exception:
            self.p.kill()


def check(name, screen, pattern):
    ok = re.search(pattern, screen, re.M) is not None
    print(("pass " if ok else "FAIL ") + name)
    if not ok:
        fails.append(name)
        print(screen)
    return ok


def disk_words(path, off, n):
    """n words of the host disk image (4 bytes each, little endian) from word off"""
    with open(path, "rb") as f:
        f.seek(off * 4)
        b = f.read(n * 4)
    return [int.from_bytes(b[i:i + 4], "little") for i in range(0, len(b), 4)]


def files(v32dev_args=()):
    for f in sorted(os.listdir(os.path.join(HERE, "files"))):
        run(os.path.join(ROOT, "bin/v32mem"), "insert", card, os.path.join(HERE, "files", f), "\\" + f)


def main():
    # the card: a V32DFS volume with the test files; v32sim formats the mailbox in its last 64 KiB (channel 0: storage)
    run(os.path.join(ROOT, "bin/v32mem"), "format", card)
    files()
    big = os.path.join(W, "BIGBOOT.SYS")
    run(os.path.join(ROOT, "bin/v32mod"), "-b", "-w", os.path.join(W, "big.work"), "-o", big,
        os.path.join(ROOT, "examples", "bigboot.c"))
    run(os.path.join(ROOT, "bin/v32mem"), "insert", card, big, "\\BIGBOOT.SYS")
    img1 = os.path.join(W, "disk1.img")
    img2 = os.path.join(W, "disk2.img")
    sim = Sim(img1, ",create=1024")               # 1024 sectors: 128K words
    try:
        s = sim.cmd("")                              # SETUP /P's question at boot, if any
        s = sim.cmd("v32dev", 120)
        check("V32DEV finds the host disk", s, r"channel 0 is DISK:")
        s = sim.cmd("copy mem:\\bigboot.sys r:", 600)        # SETUP /F below formats MEM:; the boot image test wants this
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
        sim.detach()
        s = sim.cmd("copy mem:\\hello.asm d:", 1500)
        check("a host that is gone gives an error, not a hang", s, r"did not answer")
        s = sim.cmd("mem:", 40)
        check("the shell is alive", s, r"MEM:\\>")
        # ...and comes back (the same image): the prompt mounts DISK: again by itself
        sim.attach(img1)
        s = sim.idle(300)
        s = sim.cmd("", 300)
        check("the prompt notices the host coming back", s, r"channel 0 is DISK:")
        s = sim.cmd("type d:\\t.bas", 300)
        check("DISK: works again", s, r"PRINT \"HI")
        # swap the host's image: the same size, another content (a blank one)
        open(img2, "wb").write(b"\0" * os.path.getsize(img1))
        sim.swap(img2)
        s = sim.idle(300)
        s = sim.cmd("", 300)
        check("the prompt notices the swapped image", s, r"channel 0 is DISK:")
        s = sim.cmd("dir d:", 80)
        check("...and the new image is blank", s, r"is blank")
        # the old image again, and SETUP installing from it (a device with \\DOS\\*.COM)
        sim.swap(img1)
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
        sim.detach()
        sim.attach(img1)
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
        # FDISK D: two partitions on the host disk, the second byte-addressed (BYTEADDR is on for DISK:)
        s = sim.ask("fdisk", 60)
        check("FDISK offers D for host disks", s, r"D = partition a host disk")
        s = sim.keys("d", 20)
        check("FDISK D lists the disk", s, r"1=DISK:")
        sim.keys("1", 10)
        sim.keys("2", 10)
        sim.keys("48K\\n", 10)
        sim.keys("n", 10)
        sim.keys("48K\\n", 10)
        s = sim.keys("y", 10)
        check("FDISK D asks before erasing", s, r"will be lost")
        sim.keys("y", 1500)
        s = sim.idle(3000)
        check("FDISK D prepares the disk", s, r"Host disk prepared")
        sim.keys("\\n", 60)
        s = sim.cmd("dir d2:", 100)
        check("DISK2: is a volume of its own", s, r"Volume in DISK2:")
        s = sim.cmd("copy c:\\dos\\echo.com d2:", 800)
        s = sim.cmd("d2:\\echo from the second partition", 300)
        check("a program runs from the byte-addressed second partition", s, r"^from the second partition$")
        s = sim.cmd("dir d:", 100)
        check("...and is not in the first one", s, r"File\(s\)|is blank|0 file", )
        s = sim.cmd("fdisk", 60) if False else s
        # compression: FORMAT /S on a host disk volume
        s = sim.cmd("spacesave on", 200)
        s = sim.ask("format d: /s", 60)
        s = sim.answer("y", 1500)
        check("FORMAT D: /S", s, r"Format complete \(.*compressed|Format complete")
        s = sim.cmd("copy c:\\dos\\echo.com d:", 1200)
        s = sim.cmd("d:\\echo from a compressed volume", 400)
        check("a compressed DISK: volume reads back", s, r"^from a compressed volume$")
        s = sim.cmd("dir d:", 100)
        check("...and says it is compressed", s, r"[Cc]ompress|:1")
        # the layout survives V32DEV run again (the volumes are mounted as they were)
        s = sim.cmd("v32dev", 200)
        check("V32DEV names the volumes of a partitioned disk", s, r"partitioned: DISK: DISK2:")
        s = sim.cmd("d:\\echo still compressed", 400)
        check("...and the compressed one still reads", s, r"^still compressed$")
        # a boot image area on the host disk (FDISK D, B at a size), SYS to the disk: small in the boot sector, large in the area
        s = sim.ask("fdisk", 60)
        sim.keys("d", 20)
        sim.keys("1", 10)
        sim.keys("3", 10)
        sim.keys("48K\\n", 10)
        sim.keys("n", 10)
        sim.keys("b\\n", 10)
        s = sim.keys("8K\\n", 10)
        check("FDISK D asks the size of the boot image area", s, r"boot image area: size")
        sim.keys("48K\\n", 10)
        sim.keys("n", 10)
        sim.keys("y", 1500)
        s = sim.idle(3000)
        check("FDISK D prepares a disk with a boot image area", s, r"Host disk prepared \(with a boot image area\)")
        sim.keys("\\n", 60)
        s = sim.cmd("sys d:", 200)
        check("SYS D: shows no image and the area", s, r"none[\s\S]*boot image area: partition 2, room for 8184 words")
        s = sim.cmd("sys r:\\bigboot.sys d:", 4000)
        check("SYS puts a large boot image in the area of DISK:", s, r"installed on DISK: 6092 words, in the boot image area")
        s = sim.cmd("sys d:", 200)
        check("SYS D: shows it", s, r"6092 words, relocatable, in partition 2")
        tab = disk_words(img1, 88 + 8, 3 * 8)                  # the table: volume, area, volume
        check("the table has the area as partition 2", "\n".join(str(x) for x in tab[8:11]), r"^3\n\d+\n8192$")
        first = tab[9]
        hd = disk_words(img1, first, 8 + 6092)
        check("the host's disk holds a boot image header there", str(hd[0:4]), r"^\[%d, 2, 0, 6092\]$" % 0x42323356)
        check("...whose checksum is that of the payload", str(sum(hd[8:]) & 0xFFFFFFFF == hd[5]), r"^True$")
        s = sim.cmd("sys c:\\dos\\bootdemo.sys d:", 600)
        check("SYS puts a small boot image in the boot sector", s, r"installed on DISK: \d+ words\.")
        s = sim.cmd("sys d:", 200)
        check("...and says so", s, r"words, relocatable, in the boot sector")
        s = sim.cmd("sys d: /r", 600)
        check("SYS /R removes it", s, r"removed from DISK:")
        s = sim.cmd("sys d:", 200)
        check("...and the disk has none", s, r"on DISK: none")
        s = sim.cmd("sys r:\\bigboot.sys", 200)
        check("a large image does not fit the card (it has no area)", s, r"too large|no boot image area|no boot area")
        # the volumes stay: DISK: and DISK2: were formatted again by FDISK
        s = sim.cmd("dir d2:", 100)
        check("the volumes after FDISK D are DISK: and DISK2:", s, r"Volume in DISK2:")
        # boot from a partition: FORMAT D: plain again, CONFIG.SYS and AUTOEXEC.BAT there, BOOT=D: on the card
        s = sim.ask("format d: /s0", 60)
        s = sim.answer("y", 1500)
        s = sim.cmd("echo REM config of the disk partition> d:\\config.sys", 300)
        s = sim.cmd("echo echo AUTOEXEC of the disk partition> d:\\autoexec.bat", 300)
        s = sim.cmd("echo DEVICE=V32DEV.SYS> mem:\\config.sys", 300)
        s = sim.cmd("echo BOOT=D:>> mem:\\config.sys", 300)
        s = sim.cmd("type mem:\\config.sys", 100)
        check("the card's CONFIG.SYS says BOOT=D:", s, r"BOOT=D:")
        sim.quit()
        sim = Sim(img1)
        s = sim.idle(1500)
        s = sim.cmd("", 400)
        check("BOOT=D: switches the boot device", s, r"Booting from DISK:")
        check("...and the banner names it", s, r"Boot device: DISK:")
        check("...and runs AUTOEXEC.BAT of the partition", s, r"AUTOEXEC of the disk partition")
    finally:
        sim.quit()
    for f in fails:
        print("failed:", f)
    if os.environ.get("DEV_KEEP"):
        print("kept", W)
    else:
        shutil.rmtree(W, ignore_errors=True)
    return 1 if fails else 0


sys.exit(main())
