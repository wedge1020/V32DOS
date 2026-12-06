#!/usr/bin/env python3
"""Check relative links and #anchors in the Markdown files given (default: tutorial/*.md).
Usage: python3 -I tools/checklinks.py [files...]   Exit 1 if a link is broken."""
import re, sys, os, glob
def slug(h):
    h = re.sub(r'`', '', h.strip().lower())
    h = re.sub(r'[^\w\- ]', '', h)
    return h.replace(' ', '-')
def anchors(path):
    out = set(); fence = False
    for l in open(path, encoding='utf-8'):
        if l.startswith('```'): fence = not fence
        if not fence:
            m = re.match(r'#{1,6}\s+(.*)', l)
            if m: out.add(slug(m.group(1)))
    return out
files = sys.argv[1:] or sorted(glob.glob('tutorial/*.md'))
bad = 0
for f in files:
    fence = False
    for n, l in enumerate(open(f, encoding='utf-8'), 1):
        if l.startswith('```'): fence = not fence
        if fence: continue
        for t in re.findall(r'\]\(([^)\s]+)\)', l):
            if re.match(r'[a-z]+:', t): continue
            p, _, a = t.partition('#')
            dst = os.path.normpath(os.path.join(os.path.dirname(f), p)) if p else f
            if not os.path.exists(dst):
                print('%s:%d: missing %s' % (f, n, t)); bad += 1
            elif a and dst.endswith('.md') and a not in anchors(dst):
                print('%s:%d: no anchor %s' % (f, n, t)); bad += 1
print('%d broken' % bad); sys.exit(1 if bad else 0)
