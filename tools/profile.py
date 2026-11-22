#!/usr/bin/env python3
"""tools/profile.py -- where do the instructions go?  (run from the project root, with the toolchain on PATH)

    python3 tools/profile.py basic [CART]     BASIC.COM running examples/BENCH.BAS
    python3 tools/profile.py asm   [CART]     ASM.COM assembling mod/zm.c's assembly (103 KB, generated with v32cc --standard)
    python3 tools/profile.py SESSION.txt [CART] [-m MODULE] [-f FILE ...]    any session of tests/ (syntax: v32sim tools/v32sim-session.py)

CART defaults to bin/V32DOS.v32; bin/V32DOSOpt.v32 (make opt) is profiled against the optimized modules (obj/modO).
The session runs in v32sim --batch with --fixed-clock --fixed-cycles --seed=1 (reproducible byte for byte); the address
profile is split into the kernel (the cart's obj/NAME.vbin.debug), the BIOS and the loaded module (its own labels: the
lowest RAM address executed is the load base).  "Instructions" is v32sim's `# cycles`: a WAIT counts once, every
instruction is one cycle.  The total includes boot and AUTOEXEC.BAT, about 1.6 M for the plain cart.  Output:
obj/profile/NAME.txt (top 40 functions) and the top 18 on the screen.  V32SIM_HOME names a v32sim checkout (its tools/ do the work).  Compare carts by running it once for each
(make opt, make opt NOHINTS=1: copy the cart and its obj/*.asm.sym, *.vbin.debug under another name between the two).
"""
import bisect, collections, os, re, shutil, subprocess, sys, tempfile

args = sys.argv[1:]
if not args:
    sys.exit(__doc__)
what = args.pop(0)
mod = None; extra = []; cart = "bin/V32DOS.v32"
while args:
    a = args.pop(0)
    if a == "-m": mod = args.pop(0)
    elif a == "-f":
        while args and not args[0].startswith("-"): extra.append(args.pop(0))
    else: cart = a
os.makedirs("obj/profile", exist_ok=True)
if what == "basic":
    sess, mod, extra = "tests/profile/basic.txt", "basic", ["examples/BENCH.BAS"]
elif what == "asm":
    sess, mod = "tests/profile/asm.txt", "asm"
    subprocess.check_call(["v32cc", "--standard", "--null", "0", "-I", "mod", "-I", ".", "-k", "main", "-o", "obj/profile/ZMS.ASM", "mod/zm.c"])
    extra = ["obj/profile/ZMS.ASM"]
else:
    sess = what
    if not mod: sys.exit("a session of your own needs -m MODULE (the module whose labels to use, e.g. -m basic)")
name = os.path.basename(cart)[:-4]
what = os.path.splitext(os.path.basename(what))[0]
moddir = "obj/modO" if name.endswith("Opt") else "obj/mod"
masm = "%s/%s.work/A.asm" % (moddir, mod)
sym = cart[:-4] + ".asm.sym"
if not os.path.exists(sym): sym = "obj/%s.asm.sym" % name
kdbg = "obj/%s.vbin.debug" % name
for f in (cart, sym, kdbg, masm, sess):
    if not os.path.exists(f): sys.exit("missing %s (make the cart / modules first)" % f)
bios = subprocess.run(["sh", os.path.join(os.path.dirname(os.path.abspath(__file__)), "findbios.sh")], capture_output=True, text=True).stdout.strip()  # tools/findbios.sh
w = tempfile.mkdtemp()
card = w + "/card.memc"
subprocess.check_call(["bin/v32mem", "format", card], stdout=subprocess.DEVNULL)
for f in [os.path.join("tests/files", x) for x in os.listdir("tests/files")] + extra:
    subprocess.check_call(["bin/v32mem", "insert", card, f, "\\" + os.path.basename(f).upper()], stdout=subprocess.DEVNULL)
SIMHOME = os.path.join(subprocess.run(["sh", os.path.join(os.path.dirname(os.path.abspath(__file__)), "simtools.sh")], capture_output=True, text=True).stdout.strip() or "/nonexistent", "..")  # v32sim's tools/: tools/simtools.sh
home = SIMHOME
subprocess.check_call([sys.executable, "-I", os.path.join(home, "tools", "v32sim-session.py"), "--prompt-symbol", "dos_print_prompt",
                       "--file", w + "/s.cmd", sess])
raw = "obj/profile/%s-%s.raw" % (name, what)
r = subprocess.run(["v32sim", "-q", "--batch", "-x", "--max-frames=200000", "-B", bios, "--fast", "--fixed-clock", "--seed=1",
                    "--fixed-cycles", "-M", card, "--symbol-file=" + sym, "--cart-c-debug=" + kdbg, "--profile-out=" + raw, cart],
                   stdin=open(w + "/s.cmd"), capture_output=True, text=True)
open("obj/profile/%s-%s.screen" % (name, what), "w").write(r.stdout)
if r.returncode:
    sys.exit("v32sim status %d: %s" % (r.returncode, r.stderr[-400:]))
shutil.rmtree(w)

# the split by region is v32sim's tools/v32sim-addrprof.py (kernel: the cart's debug file, bios, module: the loaded program's own
# labels, rebased to origin 0 because the lowest RAM address executed is the load base)
tmp = tempfile.mkdtemp()
subprocess.check_call(["v32as", "-g", "-o", tmp + "/m.vbin", masm], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
with open(tmp + "/m.debug", "w") as f:                                  # address,file,line,label with the cart base taken off
    for line in open(tmp + "/m.vbin.debug", errors="replace"):
        p = line.rstrip("\n").split(",")
        if len(p) >= 4 and p[0].startswith("0x"):
            p[0] = "0x%X" % (int(p[0], 16) - 0x20000000)
            f.write(",".join(p) + "\n")
home = SIMHOME
prof = os.path.join(home, "tools", "v32sim-addrprof.py")
if not os.path.exists(prof): sys.exit("v32sim-addrprof.py not found: set V32SIM_HOME to a v32sim checkout (see tools/simtools.sh)")
out = "obj/profile/%s-%s.txt" % (name, what)
r = subprocess.run([sys.executable, "-I", prof, raw, "--map", "kernel:" + kdbg, "--map", "module:%s/m.debug@AUTO" % tmp, "-n", "40", "-o", out],
                   capture_output=True, text=True)
shutil.rmtree(tmp)
if r.returncode: sys.exit(r.stderr)
print("%s %s: %s" % (name, what, "\n".join(r.stdout.splitlines()[:19])))
