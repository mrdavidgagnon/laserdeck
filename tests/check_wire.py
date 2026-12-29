#!/usr/bin/env python3
"""Checks recorded points against the zone rectangles, as the controller got them.
usage: check_wire.py out_dir 'laser:danger,x,y,w,h' ...   (no zones listed = whole field is safe)"""
import sys, numpy as np
d = sys.argv[1]; zones = {i: [] for i in range(4)}
for a in sys.argv[2:]:
    l, r = a.split(":"); zones[int(l)].append([float(v) for v in r.split(",")])
bad_total = 0
for i in range(4):
    p = np.fromfile(f"{d}/dac{i}.bin", np.float32).reshape(-1, 6)
    x = (p[:, 1] / 32767 + 1) * 400; y = (1 - p[:, 2] / 32767) * 400; lit = p[:, 3:6].max(1) > 0
    # walk each step the mirrors take in 9 pieces
    t = np.linspace(0, 1, 9)[None]; X = np.r_[x[:1], x[:-1]][:, None] * (1 - t) + x[:, None] * t; Y = np.r_[y[:1], y[:-1]][:, None] * (1 - t) + y[:, None] * t
    safe = np.zeros_like(X, bool); dang = np.zeros_like(X, bool); any_safe = any(not z[0] for z in zones[i])
    if not any_safe: safe[:] = True
    for g, zx, zy, w, h in zones[i]:
        k = (X > zx + .05) & (X < zx + w - .05) & (Y > zy + .05) & (Y < zy + h - .05) if g else (X >= zx - .05) & (X <= zx + w + .05) & (Y >= zy - .05) & (Y <= zy + h + .05)
        if g: dang |= k
        else: safe |= k
    bad = lit & (dang | ~safe).any(1); bad_total += bad.sum(); tl = p[lit, 0]
    inside = dang.any(1).sum()
    print(f"laser {i+1}: {len(p):7d} points, {lit.sum():7d} lit, {bad.sum()} lit in a forbidden place; mirrors crossed danger dark {inside} times; peak level {p[:,3:6].max()/65535:.3f}; lit from {tl.min() if len(tl) else 0:.2f}s to {tl.max() if len(tl) else 0:.2f}s")
sys.exit(int(bad_total > 0))
