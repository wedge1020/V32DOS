#!/usr/bin/env python3
"""mkcmd.py --file OUT SESSION.txt   -- write a v32sim command file that types a session into V32DOS.

SESSION.txt: one command per line, `[FRAMES:]command`, `#` lines are comments, an empty line types just Enter.
The file waits (watch on TIM_FrameCounter) until frame N, types the command on a v32kbd on gamepad port 2, waits
FRAMES (default 120) more, and dumps the screen with `console`. Counting starts at frame 420: the BIOS logo and the
cartridge's own start-up are over by then.
"""
import sys
if len(sys.argv) != 4 or sys.argv[1] != "--file":
    sys.exit(__doc__)
out, sess = sys.argv[2], sys.argv[3]
cmds = []
for line in open(sess):
    line = line.rstrip("\n")
    if line.startswith("#"):
        continue
    cmds.append(line)
while cmds and cmds[-1] == "":
    cmds.pop()
o = ["kbd attach 2"]
f = [420]
def wait(step):
    f[0] += step
    o.extend(["watch TIM_FrameCounter = %d fw" % f[0], "continue", "unwatch fw"])
for c in cmds:
    n = 120
    head, sep, rest = c.partition(":")
    if sep and head.isdigit():
        n, c = int(head), rest
    wait(60)
    o.append('kbd type "%s\\n"' % c.replace("\\", "\\\\"))
    wait(n)
    o.append("console")
o.append("quit")
open(out, "w").write("\n".join(o) + "\n")
