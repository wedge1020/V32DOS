#!/usr/bin/env python3
"""tools/profile.py -- where do the instructions go?  (run from the project root, with the toolchain on PATH)

    python3 tools/profile.py basic [CART]     BASIC.COM running examples/BENCH.BAS
    python3 tools/profile.py asm   [CART]     ASM.COM assembling mod/zm.c's assembly (103 KB, generated with v32cc --standard)
    python3 tools/profile.py SESSION.txt [CART] [-m MODULE] [-f FILE ...]    any tests/mkcmd.py session

CART defaults to bin/V32DOS.v32; bin/V32DOSOpt.v32 (make opt) is profiled against the optimized modules (obj/modO).
The session runs in v32sim --batch with --fixed-clock --fixed-cycles --seed=1 (reproducible byte for byte); the address
profile is split into the kernel (the cart's obj/NAME.vbin.debug), the BIOS and the loaded module (its own labels: the
lowest RAM address executed is the load base).  "Instructions" is v32sim's `# cycles`: a WAIT counts once, every
instruction is one cycle.  The total includes boot and AUTOEXEC.BAT, about 1.6 M for the plain cart.  Output:
obj/profile/NAME.txt (top 40 functions) and the top 18 on the screen.  Compare carts by running it once for each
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
bios = os.environ.get("V32DOS_BIOS") or shutil.which("StandardBios.v32")
w = tempfile.mkdtemp()
card = w + "/card.memc"
subprocess.check_call(["bin/v32mem", "format", card], stdout=subprocess.DEVNULL)
for f in [os.path.join("tests/files", x) for x in os.listdir("tests/files")] + extra:
    subprocess.check_call(["bin/v32mem", "insert", card, f, "\\" + os.path.basename(f).upper()], stdout=subprocess.DEVNULL)
subprocess.check_call([sys.executable, "tests/mkcmd.py", "--file", w + "/s.cmd", sess])
raw = "obj/profile/%s-%s.raw" % (name, what)
r = subprocess.run(["v32sim", "-q", "--batch", "-x", "--max-frames=200000", "-B", bios, "--fast", "--fixed-clock", "--seed=1",
                    "--fixed-cycles", "-M", card, "--symbol-file=" + sym, "--cart-c-debug=" + kdbg, "--profile-out=" + raw, cart],
                   stdin=open(w + "/s.cmd"), capture_output=True, text=True)
open("obj/profile/%s-%s.screen" % (name, what), "w").write(r.stdout)
if r.returncode:
    sys.exit("v32sim status %d: %s" % (r.returncode, r.stderr[-400:]))
shutil.rmtree(w)

def names(path, strip):                       # (address, name) of every label in a v32as -g debug file
    L = []
    for line in open(path, errors="replace"):
        p = line.rstrip("\n").split(",")
        if p[0].startswith("0x") and len(p) >= 4 and p[3]:
            L.append((int(p[0], 16), strip(p[3])))
    return sorted(L)
kern = names(kdbg, lambda n: re.sub(r"^__function_|_s\d+(__.*)?$", "", n))
tmp = tempfile.mkdtemp()
subprocess.check_call(["v32as", "-g", "-o", tmp + "/m.vbin", masm], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
modl = []
for line in open(tmp + "/m.vbin.debug", errors="replace"):          # functions only: not the labels inside them
    p = line.rstrip("\n").split(",")
    if len(p) >= 4 and p[3].startswith("__function_") and not re.search(r"_s\d+__|_return$", p[3]):
        modl.append((int(p[0], 16) - 0x20000000, re.sub(r"^__function_|_s\d+$", "", p[3])))
modl.sort(); shutil.rmtree(tmp)
cnt, total = {}, 0
for line in open(raw):
    if line.startswith("#"):
        m = re.match(r"# cycles (\d+)", line)
        total = int(m.group(1)) if m else total
    else:
        p = line.split(); cnt[int(p[0], 16)] = int(p[1])
ram = [a for a in cnt if a < 0x10000000]
base = min(ram) if ram else 0
agg, cls = collections.Counter(), collections.Counter()
for a, c in cnt.items():
    if a >= 0x20000000:
        i = bisect.bisect_right(kern, (a, "\xff")) - 1; n = "kernel:" + (kern[i][1] if i >= 0 else "?"); cls["kernel"] += c
    elif a >= 0x10000000:
        n = "bios"; cls["bios"] += c
    else:
        i = bisect.bisect_right(modl, (a - base, "\xff")) - 1; n = "module:" + (modl[i][1] if i >= 0 else "?"); cls["module"] += c
    agg[n] += c
head = "%s %s: %d instructions (module %d, kernel %d, bios %d), module base 0x%X" % (name, what, total, cls["module"], cls["kernel"], cls["bios"], base)
out = "obj/profile/%s-%s.txt" % (name, what)
with open(out, "w") as f:
    f.write(head + "\n")
    for n, c in agg.most_common(40): f.write("%10d %5.1f%%  %s\n" % (c, 100.0 * c / total, n))
print(head)
for n, c in agg.most_common(18): print("%10d %5.1f%%  %s" % (c, 100.0 * c / total, n))
