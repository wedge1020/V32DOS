#!/usr/bin/env python3
"""stageromvol.py -- fill romvol/ (the files of BIOS:) with the V32DOS install set.

    python3 tools/stageromvol.py [dos-project-dir]        (run in the BIOS directory)

BIOS: is THE installation source: SETUP.COM, CONFIG.SYS and AUTOEXEC.BAT at its root, and
everything C:\\DOS has (minus SETUP.COM) in BIOS:\\DOS. The module files come from the V32DOS
build (obj/mod/), the text files and command stubs from its sources (src/fs.c, src/cmdtab.c).
romvol/CONFIG.SYS and romvol/AUTOEXEC.BAT are the hand-written ones and are never touched.
Run it after V32DOS's mod/build.sh, before tools/mkromvol.sh.
"""
import ast, os, re, sys

dos = sys.argv[1] if len(sys.argv) > 1 else ".."
fs = open(os.path.join(dos, "src/fs.c")).read()
ct = open(os.path.join(dos, "src/cmdtab.c")).read()
mods = os.path.join(dos, "obj/mod")

def cstr(name):
    m = re.search(r"static char \*%s =\s*((?:\"(?:[^\"\\]|\\.)*\"\s*)+);" % name, fs)
    return "".join(ast.literal_eval(s) for s in re.findall(r"\"(?:[^\"\\]|\\.)*\"", m.group(1)))

def put(path, data):
    path = os.path.join("romvol", path)
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    open(path, "wb").write(data if isinstance(data, bytes) else data.encode("latin-1"))

# the root: the install disk's files, but for the two that say how B: boots
put("README.TXT", "This is V32BIOS's ROM disk, B:, the V32DOS install source. SETUP.COM installs\n"
    "V32DOS from here onto the memory card. The text below is C:\\README.TXT.\n\n" + cstr("cart_readme"))
put("HELP.TXT", cstr("cart_helptxt"))
put("BYTEADDR.TXT", cstr("cart_byteaddr"))
put("COMMAND.COM", cstr("cart_command"))
for f in ("BYTEADDR.SYS", "SPACESAVE.SYS", "V32DEV.SYS", "SETUP.COM"):
    put(f, open(os.path.join(mods, f), "rb").read())

# B:\DOS: the stubs and the programs, as C:\DOS has them (no SETUP.COM: it is at the root)
files = re.findall(r'"([A-Z0-9]+\.COM)"', ct.split("stub_file")[1].split("};")[0])
cmds = re.findall(r'"([A-Z0-9]+)"', ct.split("stub_cmd")[1].split("};")[0])
for f, c in zip(files, cmds):
    kind = "DRIVER %s.SYS" % c if c in ("BYTEADDR", "SPACESAVE", "V32DEV") else "BUILTIN " + c
    put("DOS/" + f, "V32COM %s\n" % kind)
for f in sorted(os.listdir(mods)):
    if f.endswith(".COM") and f != "SETUP.COM" or f == "BOOTDEMO.SYS":
        put("DOS/" + f, open(os.path.join(mods, f), "rb").read())
print("romvol staged:", sum(len(fs_) for _, _, fs_ in os.walk("romvol")), "files")
