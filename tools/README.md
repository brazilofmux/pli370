# pli/tools -- the oracles and the corpus fetcher

Each runner compiles, links and runs one PL/I program with an outside
compiler and prints what the program printed.  Nothing here contains
any of those compilers; they live in `~/refs/pli` (see
`docs/plans/pli.md`, P0).

| script   | compiler                     | where it runs                        |
|----------|------------------------------|--------------------------------------|
| `plfrun` | IBM PL/I (F), IEMAA          | TK5 (MVS 3.8j); `tk5-up` first       |
| `isrun`  | Iron Spring PL/I 1.4.1       | podman, amd64, `--network=none`      |
| `p80run` | Digital Research PL/I-80 1.4 | ~/z80's real CP/M 2.2, scripted keys |

    plfrun prog.pli [input]   # SYSPRINT to stdout; IEM messages and step
                              # RCs in prog.plf, the job in prog.plflst
    isrun prog.pli [args]     # listing in prog.lst
    p80run prog.pli           # compile and link messages in prog.p80

What each needs:

- **plfrun**: TK5 up, mvsops in `~/mvsops` (`MVS=` names its `bin`).
  Source lines must end by column 72 (PL/I (F)'s margins are 2-72; the
  script shifts every line right one column).  PL/I (F) wants upper
  case outside strings.  Marker steps bracket GO's output, and the
  script waits for the printer to finish rather than trusting tk5-run's
  two-second slice.  The card reader's table turns `|` into 0x6A, not
  PL/I's OR (0x4F), so the deck carries Latin-1 0xD7 for it, the byte
  that arrives as 0x4F; `^` arrives as NOT already.
- **isrun**: the image, built once from `ironspring.Containerfile`
  (its header has the command), and the unpacked distribution at
  `IS=` (default `~/refs/pli/ironspring/pli-1.4.1`).  The compiler is a
  closed binary from outside: it sees its own tree read-only and a
  scratch copy of the source, with no network.  The program is killed
  inside the container after `IS_TIMEOUT` seconds (60): a timeout
  outside stops only the podman client.
- **p80run**: the distribution's DISK1 at `P80=` (default
  `~/refs/pli/pli80/DISK1`) and `~/z80` built (`Z80=`).  A 16-bit
  compiler: FIXED BINARY to 15, BIT to 16, CHARACTER to 254, no FLOAT
  DECIMAL; it says `NOT IMP` beyond them.  CP/M file names: 8
  characters.

The three print the same values with different layout -- blank lines
before the first `PUT SKIP`, `PUT LIST`'s tab stops -- so a comparison
normalizes layout or holds each test to one oracle.

`rosetta.py` fetches Rosetta Code's PL/I and PL/I-80 solutions into
`~/refs/pli/rosetta` (GFDL; not in git), one second between pages.
