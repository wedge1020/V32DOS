#!/usr/bin/env python3
"""
mksound.py - build assets/BiosSound.wav for V32BIOS

A Vircon32 BIOS owns exactly ONE sound. V32BIOS keeps the stock BIOS sound
(the startup chime, 105728 sample frames) untouched at the start of that one
sound and APPENDS a few short "cells" that the BIOS plays by positioning a
channel inside the sound (SPU_ChannelPosition) -- see inc/sounds.h, which
this script also writes, and docs/SOUND.md.

    cell        what it is
    ----------  --------------------------------------------------------------
    STOCK       the stock BIOS sound, bit for bit (sample 0 .. 105727)
    TICK        ONE video frame (735 samples) holding a single click and then
                silence. Looped by the SPU (loop points = this cell) it is a
                60 Hz click train; the channel SPEED turns it into a slow
                "tick tick tick" (speed 0.5). This is
                the memory-test sound.
    BEEP        the POST-complete beep: ~1 kHz, 160 ms, then silence.
    ERROR       the error beep: ~400 Hz, 450 ms, then silence.
    TONE        V32DOS's square wave, looped, pitched by the channel speed (BIOS: boot device).
    HDD         the hard drive sounds (tools/mkhdd.py in the V32DOS tree): UP, SEEK and CLICK.

One-shot cells are followed by 0.3 s or more of silence so that a channel
that is not stopped explicitly just runs out into silence.

usage:  tools/mksound.py [--stock assets/BiosSound.stock.wav]
                         [--out assets/BiosSound.wav] [--header inc/sounds.h]
Needs only the Python standard library. Output is deterministic.
"""
import argparse, array, math, os, random, struct, sys, wave

# the hard drive cells are made by V32DOS's own tools/mkhdd.py (the cartridge plays the same ones from assets/hdd.wav)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
import mkhdd

RATE = 44100
FRAME = RATE // 60            # 735 samples per video frame
TONE_CYCLE = 32               # samples in one cycle of the TONE cell
TONE_CYCLES = 40              # cycles in its looped part


def read_stock(path):
    w = wave.open(path, 'rb')
    assert w.getnchannels() == 2 and w.getsampwidth() == 2 and w.getframerate() == RATE, \
        "stock sound must be 44100 Hz, 16-bit, stereo"
    n = w.getnframes()
    raw = w.readframes(n)
    a = array.array('h')
    a.frombytes(raw)
    return a, n          # interleaved L,R


def clamp16(x):
    v = int(round(x * 32767))
    return max(-32768, min(32767, v))


def tick_cell():
    """one click, then silence, exactly FRAME samples"""
    rng = random.Random(32)
    out = [0.0] * FRAME
    out[0], out[1], out[2] = 0.85, -0.65, 0.35                  # the spike
    for n in range(3, 330):
        env = math.exp(-n / 26.0)
        tone = math.sin(2 * math.pi * 2400 * n / RATE)
        noise = rng.uniform(-1, 1) * math.exp(-n / 9.0)
        out[n] = 0.55 * env * tone + 0.30 * noise
    out[-1] = 0.0
    return out


def tone_cell(freq, ms, total_s, amp):
    """a PC-speaker flavoured beep (square, rounded a little), then silence"""
    n_on = int(RATE * ms / 1000)
    total = int(RATE * total_s)
    out = [0.0] * total
    lp = 0.0
    attack = int(RATE * 0.003)
    release = int(RATE * 0.006)
    for n in range(n_on):
        sq = 1.0 if math.sin(2 * math.pi * freq * n / RATE) >= 0 else -1.0
        lp += 0.35 * (sq - lp)                                  # soften the edges
        env = 1.0
        if n < attack:
            env = n / attack
        if n > n_on - release:
            env = max(0.0, (n_on - n) / release)
        out[n] = amp * env * lp
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--stock', default='assets/BiosSound.stock.wav')
    ap.add_argument('--out', default='assets/BiosSound.wav')
    ap.add_argument('--header', default='inc/sounds.h')
    args = ap.parse_args()

    stock, stock_n = read_stock(args.stock)
    samples = array.array('h', stock)          # interleaved stereo

    def pad_to(frame_index):
        have = len(samples) // 2
        assert have <= frame_index
        samples.extend([0] * ((frame_index - have) * 2))

    def put(cells):
        for c in cells:
            v = clamp16(c)
            samples.append(v)
            samples.append(v)

    cells = {}

    pad_to(106000)
    cells['TICK'] = (len(samples) // 2, FRAME)
    put(tick_cell())

    pad_to(107000)
    beep = tone_cell(1000, 160, 0.5, 0.45)
    cells['BEEP'] = (len(samples) // 2, len(beep))
    put(beep)

    pad_to(129100)
    err = tone_cell(400, 450, 0.7, 0.45)
    cells['ERROR'] = (len(samples) // 2, len(err))
    put(err)

    pad_to(160000)
    # TONE: V32DOS's PLAY/SOUND/BEEP voice (the cart's tone.wav): a square wave of 32 samples
    # to the cycle, 40 looped cycles plus one of padding. Looped over [start, start+1279] and
    # played at speed f / 1378.125 it sounds f Hz. V32DOS finds it through the ROM volume's header.
    tone = []
    for n in range(TONE_CYCLES * TONE_CYCLE + TONE_CYCLE):
        tone.append((9000 if (n % TONE_CYCLE) < TONE_CYCLE // 2 else -9000) / 32767.0)
    cells['TONE'] = (len(samples) // 2, len(tone))
    put(tone)

    pad_to(165000)
    # HDD: the hard drive sounds (tools/mkhdd.py): UP at power on, SEEK and CLICK for an access. The cells sit
    # inside it at the offsets of mkhdd (HDD_*_AT); V32DOS run from the BIOS finds the start in word 6 of the
    # ROM volume's header.
    hdd = mkhdd.build()
    cells['HDD'] = (len(samples) // 2, len(hdd))
    put(hdd)
    total = len(samples) // 2

    w = wave.open(args.out, 'wb')
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(samples.tobytes())
    w.close()

    with open(args.header, 'w') as h:
        h.write('#pragma once\n')
        h.write('////////////////////////////////////////////////////////////////////////////////////////\n')
        h.write('//\n')
        h.write('// sounds.h - positions inside the BIOS sound (GENERATED by tools/mksound.py, do not edit)\n')
        h.write('//\n')
        h.write('// All numbers are sample frames (44100 Hz). The stock BIOS sound occupies\n')
        h.write('// 0 .. SND_STOCK_LENGTH-1 and is left exactly as it was.\n')
        h.write('//\n')
        h.write('////////////////////////////////////////////////////////////////////////////////////////\n')
        h.write('#define  SND_STOCK_START         0\n')
        h.write('#define  SND_STOCK_LENGTH        %d\n' % stock_n)
        for name in ('TICK', 'BEEP', 'ERROR', 'TONE', 'HDD'):
            start, length = cells[name]
            h.write('#define  %-24s %d\n' % ('SND_%s_START' % name, start))
            h.write('#define  %-24s %d\n' % ('SND_%s_LENGTH' % name, length))
        h.write('#define  SND_TICK_LOOP_START     SND_TICK_START\n')
        h.write('#define  SND_TICK_LOOP_END       (SND_TICK_START + SND_TICK_LENGTH - 1)\n')
        h.write('#define  SND_TONE_LOOP_END       %d\n' % (cells['TONE'][0] + TONE_CYCLES * TONE_CYCLE - 1))
        hs = cells['HDD'][0]
        for name, at in (('UP', mkhdd.UP_AT), ('SEEK', mkhdd.SEEK_AT), ('CLICK', mkhdd.CLICK_AT)):
            h.write('#define  %-24s %d\n' % ('SND_HDD_%s_START' % name, hs + at))
        h.write('#define  SND_HDD_UP_LENGTH       %d\n#define  SND_HDD_SEEK_LENGTH     %d\n#define  SND_HDD_CLICK_LENGTH    %d\n' %
                (mkhdd.UP_LEN, mkhdd.SEEK_LEN, mkhdd.CLICK_LEN))
        h.write('#define  SND_TOTAL_LENGTH        %d\n' % total)

    print("wrote %s (%d frames, %.2f s) and %s" % (args.out, total, total / RATE, args.header))
    for name, (s, l) in cells.items():
        print("  %-5s start %6d  length %6d  (%.0f ms)" % (name, s, l, 1000.0 * l / RATE))


if __name__ == '__main__':
    main()
