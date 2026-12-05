#!/usr/bin/env python3
"""grender.py -- G's answer (SLOW-32's .expected) as MVS prints it.

    python3 -I tools/grender.py NAME.expected > NAME.g

SLOW-32's run writes the standard's stream to stdout -- a linemark
"\\n", a pagemark "\\f", a carriage return "\\r" -- with the run time's
comments (stderr's "pli: " lines) among it.  On MVS SYSPRINT is a
printer file of ASA records (runtime/port.py), SYSTERM a file apart, and
tools/run370.py takes SYSPRINT from the printer as tools/plfrun takes
PL/I (F)'s.  This makes the first into the last, so that the two
compare byte for byte:

1. the comments out: each "pli: " line, and the empty line after it if
   there is one -- SYSPRINT's line mark, which comes after the comment
   when the comment was written in the middle of SYSPRINT's line (not
   before SYSPRINT has written anything: its column is 0 then);
2. the stream into records as port.py makes them: a line ends at a
   linemark or a carriage return, an empty line a pagemark ends is
   not written, and each record's carriage control is what came
   before it ('1' for the first);
3. the records as JES2 and the printer write them: a '1' a form feed
   before the data, ' ' a line feed, '+' a carriage return, and a
   carriage return after the last;
4. as plfrun reads the printer file: form feeds and carriage returns
   made line ends, trailing blanks dropped -- with the line end the
   next data set's form feed makes.
"""
import sys

text = open(sys.argv[1], encoding='latin-1').read()

# 1. the comments
lines = text.split('\n')
keep = []
skip = False
for l in lines:
    if l.startswith('pli: '):
        skip = True
        continue
    # (but before any of SYSPRINT's output its column is 0: no line
    # end came before the comment, and the empty line is SYSPRINT's)
    if skip and l == '' and keep:
        skip = False
        continue
    skip = False
    keep.append(l)
stream = '\n'.join(keep)

# 2. records
recs = []
cc = '1'
cur = []
for c in stream:
    if c == '\n':
        recs.append((cc, ''.join(cur))); cur = []; cc = ' '
    elif c == '\r':
        recs.append((cc, ''.join(cur))); cur = []; cc = '+'
    elif c == '\f':
        if cur:
            recs.append((cc, ''.join(cur))); cur = []
        cc = '1'
    else:
        cur.append(c)
if cur:
    recs.append((cc, ''.join(cur)))

# 3. the printer file
raw = ''.join({'1': '\f', ' ': '\n', '+': '\r'}[k] + d for k, d in recs) + '\r' + '\f'

# 4. plfrun's reading, up to the next data set's line, and a skip to a
# new page one line end however JES2 wrote it (tools/run370.py's .gout)
out = raw.replace('\r\n', '\n').replace('\r\f', '\f').replace('\f', '\n').replace('\r', '\n')
outl = [l.rstrip(' ') for l in out.split('\n')]
sys.stdout.write('\n'.join(outl[:-1]) + '\n')
