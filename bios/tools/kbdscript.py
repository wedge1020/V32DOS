#!/usr/bin/env python3
"""Make a v32shot script of v32kbd events on gamepad port 2 (index 1... the 'port' arg is 2 as in
the debuggerBIOS-ng tests).

usage: kbdscript.py "30:+DEL 32:-DEL 60:+LCTRL 62:+s ..." > out.script
   frame:+KEY press, frame:-KEY release. KEY is a name (DEL ESC ENTER UP DOWN LEFT RIGHT F1..F12
   LCTRL TAB BACKSPACE) or a single character. Gamepad 1 is connected too.
"""
import sys
NAMES = {'UP':1,'DOWN':2,'LEFT':3,'RIGHT':4,'BACKSPACE':8,'TAB':9,'LCTRL':10,'RCTRL':11,
         'ENTER':13,'ESC':27,'DEL':127,'SPACE':32}
for i in range(12): NAMES['F%d'%(i+1)] = 14+i
BTN = ['left','right','up','down','start','a','b','x','y','l','r']
def code(k):
    if k.upper() in NAMES: return NAMES[k.upper()]
    assert len(k)==1, k
    return ord(k)
port = 2
out = ['0 connect 0 1', '0 connect %d 1' % port]
held = set(); strobe = 1
for ev in sys.argv[1].split():
    f, rest = ev.split(':')
    pressed = rest[0]=='+'
    c = code(rest[1:])
    bits = (strobe) | (4 if pressed else 0) | (c << 4)
    want = set(BTN[i] for i in range(11) if bits>>i & 1)
    for b in sorted(held-want): out.append('%s release %d %s' % (f,port,b))
    for b in sorted(want-held): out.append('%s press %d %s' % (f,port,b))
    held = want
    strobe = 3 - strobe
out.append('end')
print('\n'.join(out))
