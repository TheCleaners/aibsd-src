#!/usr/bin/env python3
#
# Copyright (c) 2026 The aiBSD contributors
# All rights reserved.
#
# SPDX-License-Identifier: BSD-2-Clause
#
"""Generate fma_cases.h, the reference table for t_fma.

Run by hand when the case list changes (never by the build):

    python3 -I gen_fma_cases.py > fma_cases.h

x*y+z is computed exactly with fractions.Fraction and rounded to
binary64 (fma) and binary32 (fmaf) in each of the four rounding modes,
subnormals and overflow included.  Inputs are finite: random operands
over a wide exponent range, near-total cancellation (z close to -x*y),
exact zero results, tiny (subnormal) results, overflowing ones, and
sums just beside halfway between two results.
Deterministic for a given seed.
"""

import random
import struct
from fractions import Fraction

SEED = 20261215
N = 1500                # cases per kind and format


class Fmt:
    def __init__(self, name, p, emin, emax, pack):
        self.name, self.p, self.emin, self.emax = name, p, emin, emax
        self.pack = pack

    def maxval(self):
        return Fraction(2 ** self.p - 1) * Fraction(2) ** (self.emax - self.p + 1)


D = Fmt("d", 53, -1022, 1023, "d")
F = Fmt("f", 24, -126, 127, "f")

RN, RZ, RU, RD = range(4)


def ilog2(m):
    """floor(log2(m)) for a positive Fraction."""
    e = m.numerator.bit_length() - m.denominator.bit_length()
    if Fraction(2) ** e > m:
        e -= 1
    elif Fraction(2) ** (e + 1) <= m:
        e += 1
    return e


def round_to(fmt, q, mode):
    """q (nonzero Fraction) rounded; returns float, or +-inf."""
    s = -1 if q < 0 else 1
    m = abs(q)
    e = max(ilog2(m), fmt.emin)
    ulp = Fraction(2) ** (e - fmt.p + 1)
    n = m / ulp
    fl = n.numerator // n.denominator
    rem = n - fl
    up = False
    if rem != 0:
        if mode == RN:
            up = rem > Fraction(1, 2) or (rem == Fraction(1, 2) and fl % 2 == 1)
        elif mode == RU:
            up = s > 0
        elif mode == RD:
            up = s < 0
    v = (fl + (1 if up else 0)) * ulp
    if v > fmt.maxval():
        if mode == RN or (mode == RU and s > 0) or (mode == RD and s < 0):
            return float("inf") * s
        v = fmt.maxval()
    return float(v) * s


def fma_exact(fmt, x, y, z, mode):
    q = Fraction(x) * Fraction(y) + Fraction(z)
    if q != 0:
        return round_to(fmt, q, mode)
    # exact zero: same-signed zeros keep their sign; otherwise +0,
    # -0 when rounding downward (IEEE 754 6.3)
    sp = (str(x)[0] == "-") != (str(y)[0] == "-")
    sz = str(z)[0] == "-"
    if x * y == 0 and z == 0 and sp == sz:
        return -0.0 if sp else 0.0
    return -0.0 if mode == RD else 0.0


def to_fmt(fmt, v):
    return struct.unpack(fmt.pack, struct.pack(fmt.pack, v))[0]


def rnd(fmt, rng, lo, hi):
    m = rng.getrandbits(fmt.p - 1) | 1 << (fmt.p - 1)
    v = m * 2.0 ** (rng.randint(lo, hi) - fmt.p + 1)
    if rng.random() < 0.5:
        v = -v
    return to_fmt(fmt, v)


def cases(fmt, rng):
    span = fmt.emax
    out = []
    for _ in range(N):         # wide random
        out.append((rnd(fmt, rng, -span // 2, span // 2),
                    rnd(fmt, rng, -span // 2, span // 2),
                    rnd(fmt, rng, -span, span)))
    for _ in range(N):         # cancellation: z near -x*y
        x = rnd(fmt, rng, -40, 40)
        y = rnd(fmt, rng, -40, 40)
        p = round_to(fmt, Fraction(x) * Fraction(y), RN)
        k = rng.randint(-3, 3)
        z = -p
        if k:
            z = to_fmt(fmt, -p * (1 + k * 2.0 ** (-fmt.p)))
        out.append((x, y, z))
    for _ in range(N // 3):    # tiny results, subnormal range
        x = rnd(fmt, rng, fmt.emin // 2 - fmt.p, fmt.emin // 2)
        y = rnd(fmt, rng, fmt.emin // 2 - 4, fmt.emin // 2)
        z = rnd(fmt, rng, fmt.emin - fmt.p, fmt.emin + 2)
        out.append((x, y, z))
    for _ in range(N // 6):    # near overflow
        x = rnd(fmt, rng, fmt.emax // 2, fmt.emax // 2 + 2)
        y = rnd(fmt, rng, fmt.emax // 2 - 2, fmt.emax // 2 + 1)
        z = rnd(fmt, rng, fmt.emax - 3, fmt.emax)
        out.append((x, y, z))
    for k in range(N // 3):    # just beside halfway between two results
        # x*y is half a unit of z's last place, off by less than a wider
        # format shows; every other case has a subnormal z
        while True:
            x = rnd(fmt, rng, 0, 0)
            y = to_fmt(fmt, 1 / x)
            d = Fraction(x) * Fraction(y) - 1
            if d != 0 and abs(d) < Fraction(1, 2 ** (fmt.p + 5)):
                break
        if k % 2:
            m = rng.getrandbits(fmt.p - 1) | 1
            z = to_fmt(fmt, float(m * Fraction(2) ** (fmt.emin - fmt.p + 1)))
            e = fmt.emin - fmt.p
        else:
            z = abs(rnd(fmt, rng, -20, 20))
            e = ilog2(Fraction(z)) - fmt.p
        h = e // 2
        x = to_fmt(fmt, x * 2.0 ** h)
        y = to_fmt(fmt, y * 2.0 ** (e - h) * rng.choice((1, -1)))
        out.append((x, y, z * rng.choice((1, -1))))
    for x, y in ((1.0, 0.0), (-1.0, 0.0), (0.0, -1.0), (-0.0, -0.0)):
        for z in (0.0, -0.0):
            out.append((x, y, z))
    return out


def lit(fmt, v):
    if v != v:
        return "NAN"
    if v in (float("inf"), float("-inf")):
        s = "INFINITY" if fmt is D else "(float)INFINITY"
        return s if v > 0 else "-" + s
    return v.hex() + ("f" if fmt is F else "")


def main():
    print("/* Generated by gen_fma_cases.py - do not edit. */")
    print("/* x*y+z computed exactly and rounded in RN, RZ, RU, RD. */\n")
    for fmt, ctype in ((D, "double"), (F, "float")):
        rng = random.Random("%d/%s" % (SEED, fmt.name))
        print("static const struct { %s in[3], out[4]; } fma_cases_%s[] = {"
              % (ctype, fmt.name))
        for x, y, z in cases(fmt, rng):
            res = [fma_exact(fmt, x, y, z, m) for m in (RN, RZ, RU, RD)]
            print("\t{ { %s, %s, %s }, { %s } }," % (
                lit(fmt, x), lit(fmt, y), lit(fmt, z),
                ", ".join(lit(fmt, r) for r in res)))
        print("};\n")


if __name__ == "__main__":
    main()
