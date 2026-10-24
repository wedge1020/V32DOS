#!/usr/bin/env python3
"""wav2vircon stand-in (no SDL2): WAV -> V32-VSND.  Handles 8/16-bit PCM, mono/stereo, resamples (linear) to 44100 Hz.
Same CLI subset as the real tool:  wav2vircon [-r RATE] [-v] -o OUT.vsnd IN.wav"""
import sys, wave, struct, array
a = sys.argv[1:]; out = None; rate = 44100; inp = None; i = 0
while i < len(a):
    if a[i] == '-o': out = a[i+1]; i += 2
    elif a[i] == '-r': rate = int(a[i+1]); i += 2
    elif a[i] in ('-v', '--verbose'): i += 1
    elif a[i] == '--version': print('wav2vircon stand-in (python)'); sys.exit(0)
    else: inp = a[i]; i += 1
if not inp: sys.exit('USAGE: wav2vircon [-r rate] [-o out] file')
if not out: out = inp.rsplit('.', 1)[0] + '.vsnd'
w = wave.open(inp); ch, sw, fr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
raw = w.readframes(n)
if sw == 1: s = [(b - 128) << 8 for b in raw]
elif sw == 2: s = list(array.array('h', raw))
else: sys.exit('unsupported sample width')
fr_l = [s[k*ch:(k+1)*ch] for k in range(n)]
st = [(f[0], f[1] if ch > 1 else f[0]) for f in fr_l]
if rate == 0: rate = fr
if fr != rate:
    m = int(len(st) * rate / fr); r = []
    for k in range(m):
        p = k * fr / rate; j = int(p); t = p - j; b = st[min(j+1, len(st)-1)]; c = st[j]
        r.append((int(c[0]+(b[0]-c[0])*t), int(c[1]+(b[1]-c[1])*t)))
    st = r
with open(out, 'wb') as f:
    f.write(b'V32-VSND' + struct.pack('<I', len(st)))
    for l, r_ in st: f.write(struct.pack('<hh', l, r_))
