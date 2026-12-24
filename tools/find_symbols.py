#!/usr/bin/env python3
"""Name library functions of a stripped PS2 ELF by matching them against an ELF whose functions are known.

    find_symbols.py <target ELF> <known ELF> <symbol_addrs.txt> [--lo 0x400000] [--hi 0x464680]

symbol_addrs.txt holds splat-style lines: `name = 0xADDR; // type:func size:0x40`. Code is compared with relocated
fields masked: jump targets, LUI immediates and the low halves that pair with them. Names spread along the call graph
from the unique matches: when a caller matches, its callees line up with the known ELF's.
Prints `name = 0xADDR  # words how`, plus the callees whose names came only from their callers.
"""
import argparse, re, struct, sys
from collections import defaultdict
import numpy as np

def load(path):
    d = open(path, "rb").read()
    phoff, phnum = struct.unpack_from("<I", d, 28)[0], struct.unpack_from("<H", d, 44)[0]
    for i in range(phnum):
        t, off, va, _, filesz = struct.unpack_from("<5I", d, phoff + 32 * i)
        if t == 1 and filesz:
            return va, np.frombuffer(d, "<u4", filesz // 4, off)
    sys.exit(f"{path}: no loadable segment")

def signature(words):
    """[(value, mask)] with every relocated field masked out."""
    out, hi = [], {28}  # registers holding a %hi() value; $gp-relative offsets move too
    for w in map(int, words):
        op, rs, rt, mask = w >> 26, w >> 21 & 31, w >> 16 & 31, 0xFFFFFFFF
        if op in (2, 3):
            mask = 0xFC000000
        elif op == 15:
            mask = 0xFFFF0000
        elif rs in hi and op in (9, 13, 25, 26, 27, 30, 31, *range(32, 64)):
            mask = 0xFFFF0000
        out.append((w & mask, mask))
        if op == 15: hi.add(rt)
        elif op == 0 and w & 63 in (0x21, 0x2D) and (rs in hi or rt in hi): hi.add(w >> 11 & 31)
        elif op == 0: hi.discard(w >> 11 & 31)
        elif op in (8, 9, 10, 11, 12, 13, 14, 24, 25, 32, 33, 34, 35, 36, 37, 38, 39, 55): hi.discard(rt)
        hi.add(28); hi.discard(0)
    return out

def index(words):
    order = np.argsort(words, kind="stable")
    return order, words[order]

def find(words, idx, sig, lo, hi):
    """Offsets in [lo, hi) where sig matches, starting from its rarest word that has no masked bits."""
    order, vals = idx
    best = None
    for i, (v, m) in enumerate(sig):
        if m != 0xFFFFFFFF: continue
        v = np.uint32(v)  # a plain int would convert the whole array on every call
        a, b = np.searchsorted(vals, v, "left"), np.searchsorted(vals, v, "right")
        if best is None or b - a < best[1] - best[0]: best = (a, b, i)
    at = order[best[0]:best[1]] - best[2] if best else np.arange(lo, hi)
    at = np.sort(at[(at >= lo) & (at + len(sig) <= hi)])
    for i, (v, m) in enumerate(sig):
        at = at[(words[at + i] & m) == v]
        if not len(at): break
    return at

def self_check():
    code = [0x3C040012, 0x24841234, 0x0C040000, 0, 0x03E00008, 0]   # lui/addiu pair, jal, jr ra
    moved = [0x3C040055, 0x24845678, 0x0C0BEEF0, 0, 0x03E00008, 0]
    other = [0x3C040055, 0x24845678, 0x0C0BEEF0, 0, 0x03E00008, 0x24020001]
    words = np.array([0] * 3 + moved + other, "<u4")
    assert list(find(words, index(words), signature(code), 0, len(words))) == [3]

def main():
    self_check()
    p = argparse.ArgumentParser()
    p.add_argument("target"); p.add_argument("known"); p.add_argument("symbols")
    p.add_argument("--lo", type=lambda s: int(s, 0), default=0); p.add_argument("--hi", type=lambda s: int(s, 0), default=0)
    a = p.parse_args()
    tva, tw = load(a.target); kva, kw = load(a.known)
    lo = ((a.lo or tva) - tva) // 4; hi = ((a.hi or tva + 4 * len(tw)) - tva) // 4

    idx = index(tw)
    known = {}
    for line in open(a.symbols, encoding="utf-8", errors="replace"):
        m = re.match(r"(\S+)\s*=\s*0x([0-9A-Fa-f]+);\s*//.*type:func(?:.*size:0x([0-9A-Fa-f]+))?", line)
        if m: known[int(m[2], 16)] = (m[1], int(m[3] or "0", 16))
    starts = sorted(known)
    for i, s in enumerate(starts):                       # no size: up to the next function
        if not known[s][1] and i + 1 < len(starts): known[s] = (known[s][0], starts[i + 1] - s)

    def code(s):
        i, n = (s - kva) // 4, known[s][1] // 4
        w = kw[i:i + n]
        while len(w) and w[-1] == 0: w = w[:-1]
        return w if len(w) and w[-1] else w
    sigs, hits = {}, {}
    for s in starts:
        w = code(s)
        if len(w) < 3 or len(w) > 4000: continue
        w = kw[(s - kva) // 4:(s - kva) // 4 + len(w) + (int(w[-1]) == 0x03E00008)]
        sigs[s] = signature(w)
        h = find(tw, idx, sigs[s], lo, hi)
        if len(h): hits[s] = [tva + 4 * int(x) for x in h]

    found, votes = {}, defaultdict(set)
    for s, h in hits.items():
        # short wrappers match by chance; only long unique ones seed the call graph
        if len(h) == 1 and len(sigs[s]) >= 8: found[s] = (h[0], "bytes")
    work = list(found)
    while work:
        s = work.pop(); t = found[s][0]
        for i in range(len(sigs[s])):
            w = int(kw[(s - kva) // 4 + i])
            if w >> 26 not in (2, 3): continue
            callee = (w & 0x3FFFFFF) << 2
            tgt = (int(tw[(t - tva) // 4 + i]) & 0x3FFFFFF) << 2
            if callee not in known: continue
            votes[callee].add(tgt)
            if callee not in found and tgt in hits.get(callee, ()):
                found[callee] = (tgt, "bytes+caller"); work.append(callee)
    for s, v in votes.items():
        if s not in found and len(v) == 1: found[s] = (next(iter(v)), "caller only")
    for s, h in hits.items():
        if s not in found and len(h) == 1: found[s] = (h[0], "bytes, short")
    for s in sorted(found, key=lambda s: found[s][0]):
        t, how = found[s]
        print(f"{known[s][0]} = 0x{t:08x}  # {len(sigs.get(s, ()))} {how}")
    print(f"{len(found)} of {len(known)} functions", file=sys.stderr)

if __name__ == "__main__":
    main()
