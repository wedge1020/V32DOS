#!/usr/bin/env python3
"""mkcmd.py --file OUT SESSION.txt   -- write a v32sim script that types a session into V32DOS.

SESSION.txt, one line each:
    #...                   a comment
    (empty)                types just Enter
    [N:][{TEXT}]command    types the command on a v32kbd (gamepad port 2), waits until it is done, then dumps the screen
    @key CHORD             presses a key chord (ctrl+c) and waits for the prompt (a program that Ctrl-C stops)
    @hold KEY FRAMES       holds KEY down for FRAMES frames (key repeat), then releases it and dumps the screen
    [N:][{TEXT}]~keys      the same, but the keys are typed without the Enter (for a program that reads single keys)
    =TEXT                  checks that the screen shows TEXT (v32sim `expect console`: ^ and $ anchor to a row)

Done is the next time the shell prints its prompt: the script sets a breakpoint on dos_print_prompt (the symbol comes from
the cartridge's obj/V32DOS.asm.sym, which run.sh hands to v32sim), so no guess about screen text or time is involved. With
{TEXT} the command is done when the screen shows TEXT instead: for a command that asks something (FORMAT's Y/N) or does not
come back to the prompt, and the next line is typed SETTLE_TEXT frames later (an answer, or the next command). N: gives {TEXT} at most N frames (default 600; the
wait ends the run with exit status 1 and v32sim names the text), the prompt wait has v32sim's --max-frames as its limit.
TEXT is taken as it is (no escapes). Run the file with `v32sim --batch -q --max-frames=N -x`: a failed `=` check or an
{TEXT} that does not come exits with status 1 and a diagnostic on stderr, the screen dumps (the golden) are the only stdout.
"""
import re
import sys

SETTLE_TYPE = 10       # frames between the prompt and the first key (the shell has to be reading keys)
SETTLE_DRAW = 6        # frames between the prompt and the screen dump (the terminal paints what the command printed)
SETTLE_TEXT = 60        # frames between the TEXT and the screen dump (the terminal may still be scrolling)
DEFAULT_TIMEOUT = 600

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

o = ["break dos_print_prompt", "kbd attach 2", "continue", "run %d" % (SETTLE_TYPE + 20)]
for c in cmds:
    if c.startswith("="):
        o.append('expect console "%s"' % c[1:])
        continue
    m = re.match(r"@hold (\S+) (\d+)$", c)
    if m:
        o += ["unbreak 0", "kbd key %s down" % m.group(1), "run %d" % int(m.group(2)), "kbd key %s up" % m.group(1),
              "run %d" % SETTLE_DRAW, "console", "break dos_print_prompt", "run %d" % SETTLE_TYPE]
        continue
    m = re.match(r"@key (\S+)$", c)
    if m:                               # a key chord (ctrl+c), then run until the prompt is back
        o += ["kbd key %s" % m.group(1), "continue", "run %d" % SETTLE_DRAW, "console", "run %d" % SETTLE_TYPE]
        continue
    timeout, wait = DEFAULT_TIMEOUT, None
    m = re.match(r"(\d+):", c)
    if m:
        timeout, c = int(m.group(1)), c[m.end():]
    m = re.match(r"\{([^}]*)\}", c)
    if m:
        wait, c = m.group(1), c[m.end():]
    if wait is not None:
        o.append("unbreak 0")           # a breakpoint stops `run` too: while waiting for TEXT the prompt routine may run (a stray Enter)
    nl = "\\n"
    if c.startswith("~"):
        c, nl = c[1:], ""
    o.append('kbd type "%s%s"' % (c.replace("\\", "\\\\"), nl))
    if wait is None:
        o += ["continue", "run %d" % SETTLE_DRAW]
    else:
        o += ['until "%s" timeout %d' % (wait, timeout), "run %d" % SETTLE_TEXT, "break dos_print_prompt"]
    o.append("console")
    o.append("run %d" % SETTLE_TYPE)
o.append("quit")
open(out, "w").write("\n".join(o) + "\n")
