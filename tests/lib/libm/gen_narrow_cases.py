#!/usr/bin/env python3
#
# Copyright (c) 2026 The aiBSD contributors
# All rights reserved.
#
# SPDX-License-Identifier: BSD-2-Clause
#
"""Generate narrow_cases.h, the reference table for t_narrow.

Run by hand when the case list changes (never by the build):

    python3 -I gen_narrow_cases.py > narrow_cases.h

The C23 narrowing functions (fadd, daddl, ffma, fsqrtl, ...) round the
exact result once to the narrower type.  Each result here is computed
exactly with fractions.Fraction (integer square roots for sqrt) and
rounded to binary32 or binary64 in each of the four rounding modes,
with a flag per mode for "inexact".  The inputs aim at double
rounding: results just above, at and just below the midpoints between
two narrow values, in the normal and subnormal ranges and at the
overflow threshold, besides random operands.  long double inputs have
at most 64 significant bits and normal exponents, so they are exact in
both the x87 extended format and binary128.  Deterministic for a given
seed.
"""

import random
from fractions import Fraction
from math import isqrt

SEED = 20261216
NRAND, NMID, NSUB, NOVF = 100, 120, 50, 24

ADD, SUB, MUL, DIV, FMA, SQRT = range(6)
OPS = (ADD, SUB, MUL, DIV, FMA, SQRT)
RN, RZ, RU, RD = range(4)
TWO = Fraction(2)


class Fmt:
    def __init__(self, p, emin, emax):
        self.p, self.emin, self.emax = p, emin, emax
        self.max = Fraction(2 ** p - 1) * TWO ** (emax - p + 1)


F = Fmt(24, -126, 127)
D = Fmt(53, -1022, 1023)
X = Fmt(64, -16382, 16383)      # inputs only


def ilog2(m):
    """floor(log2(m)) for a positive Fraction."""
    e = m.numerator.bit_length() - m.denominator.bit_length()
    if TWO ** e > m:
        e -= 1
    elif TWO ** (e + 1) <= m:
        e += 1
    return e


def sgn(q):
    return (q > 0) - (q < 0)


def finish(fmt, s, fl, cmp, exact, ulp, mode):
    """Round fl + rem (rem compared with 1/2 by cmp) times ulp."""
    up = False
    if not exact:
        if mode == RN:
            up = cmp > 0 or (cmp == 0 and fl % 2 == 1)
        elif mode == RU:
            up = s > 0
        elif mode == RD:
            up = s < 0
    v = (fl + up) * ulp
    if v > fmt.max:
        if mode == RN or (mode == RU and s > 0) or (mode == RD and s < 0):
            return (s, None, True)          # infinity
        return (s, fmt.max, True)
    return (s, v, not exact)


def round_q(fmt, q, mode):
    """Nonzero Fraction q rounded: (sign, magnitude or None, inexact)."""
    s, m = sgn(q), abs(q)
    ulp = TWO ** (max(ilog2(m), fmt.emin) - fmt.p + 1)
    n = m / ulp
    fl = n.numerator // n.denominator
    rem = n - fl
    return finish(fmt, s, fl, sgn(rem - Fraction(1, 2)), rem == 0, ulp, mode)


def round_sqrt(fmt, q, mode):
    """sqrt of a positive Fraction q, rounded."""
    ulp = TWO ** (max(ilog2(q) // 2, fmt.emin) - fmt.p + 1)
    r = q / (ulp * ulp)
    fl = isqrt(r.numerator // r.denominator)
    half = (fl + Fraction(1, 2)) ** 2
    return finish(fmt, 1, fl, sgn(r - half), fl * fl == r, ulp, mode)


def to_w(fmt, q):
    """q rounded to nearest in the input format, as a Fraction."""
    if q == 0:
        return Fraction(0)
    s, v, _ = round_q(fmt, q, RN)
    return s * v


def result(op, a, nfmt, mode):
    """(sign, magnitude or None for inf, inexact) of op on a."""
    x, y, z = a
    if op == SQRT:
        return round_sqrt(nfmt, x, mode)            # x > 0 here
    q = {ADD: x + y, SUB: x - y, MUL: x * y, DIV: x / y if y else None,
         FMA: x * y + z}[op]
    if q != 0:
        return round_q(nfmt, q, mode)
    # exact zero (no input here is a signed zero)
    if op in (MUL, DIV):
        return (sgn(x) * sgn(y) or 1, Fraction(0), False)
    return (-1 if mode == RD else 1, Fraction(0), False)


def rnd(fmt, rng, lo, hi, pos=False):
    m = rng.getrandbits(fmt.p - 1) | 1 << (fmt.p - 1)
    v = m * TWO ** (rng.randint(lo, hi) - fmt.p + 1)
    return v if pos or rng.random() < 0.5 else -v


def midpoints(n, rng, count, sub):
    """Midpoints between two neighbouring n-values (normal or subnormal)."""
    out = []
    for _ in range(count):
        if sub:
            k = rng.randrange(1, 2 ** (n.p - 1))
            lo = k * TWO ** (n.emin - n.p + 1)
            m = lo + TWO ** (n.emin - n.p)
        else:
            lo = rnd(n, rng, n.emin + 1, n.emax - 1, pos=True)
            m = lo + TWO ** (ilog2(lo) - n.p)
        out.append(m if rng.random() < 0.5 else -m)
    return out


def ovf_points(n, rng, count):
    """Around the overflow threshold max + ulp/2 and max."""
    ulp = TWO ** (n.emax - n.p + 1)
    pts = [n.max + ulp / 2, n.max, n.max + ulp / 4, n.max - ulp / 2]
    out = []
    for i in range(count):
        m = pts[i % len(pts)]
        out.append(m if i % 2 == 0 else -m)
    return out


def near(w, n, rng, m, op):
    """Inputs for op whose exact result is m, or m plus a tiny bit."""
    em = ilog2(abs(m))
    k = rng.randint(n.p + 2, w.p + 12)
    tiny = TWO ** (em - k) * rng.choice((-1, 0, 1))
    if op == ADD:
        return (m, tiny, 0)
    if op == SUB:
        return (m, -tiny, 0)
    if op == MUL:
        y = rnd(w, rng, -3, 3)
        return (to_w(w, m / y), y, 0)
    if op == DIV:
        y = rnd(w, rng, -3, 3)
        return (to_w(w, m * y), y, 0)
    if op == FMA:
        x = rnd(w, rng, em // 2 - 2, em // 2 + 2)
        y = rnd(w, rng, em // 2 - 2, em // 2 + 2)
        return (x, y, to_w(w, m - x * y + tiny))
    return (to_w(w, m * m), 0, 0)               # SQRT, m > 0


def cases(w, n, rng):
    out = []
    for op in OPS:
        for _ in range(NRAND):
            if op == ADD or op == SUB:
                a = (rnd(w, rng, n.emin - n.p - 4, n.emax + 1),
                     rnd(w, rng, n.emin - n.p - 4, n.emax + 1), 0)
            elif op == MUL:
                h = (n.emax + 2) // 2
                a = (rnd(w, rng, -h - n.p, h), rnd(w, rng, -h - n.p, h), 0)
            elif op == DIV:
                h = (n.emax + 2) // 2
                a = (rnd(w, rng, -h - n.p, h), rnd(w, rng, -h, h + n.p), 0)
            elif op == FMA:
                h = (n.emax + 2) // 2
                a = (rnd(w, rng, -h, h), rnd(w, rng, -h, h),
                     rnd(w, rng, n.emin - n.p, n.emax + 1))
            else:
                a = (rnd(w, rng, 2 * (n.emin - n.p) - 2, 2 * n.emax + 2,
                         pos=True), 0, 0)
            out.append((op, a))
        pts = (midpoints(n, rng, NMID, False) +
               midpoints(n, rng, NSUB, True) + ovf_points(n, rng, NOVF))
        for m in pts:
            if op == SQRT:
                m = abs(m)
            out.append((op, near(w, n, rng, m, op)))
    return out


def hexlit(q, suffix):
    if q == 0:
        return "0x0p+0" + suffix
    s = "-" if q < 0 else ""
    q = abs(q)
    e = 0
    while q.denominator != 1:
        q *= 2
        e -= 1
    m = q.numerator
    while m % 2 == 0:
        m //= 2
        e += 1
    return "%s0x%xp%+d%s" % (s, m, e, suffix)


def reslit(r, ctype, suffix):
    s, v, _ = r
    if v is None:
        return ("-" if s < 0 else "") + "(%s)INFINITY" % ctype
    if v == 0:
        return ("-" if s < 0 else "") + "0x0p+0" + suffix
    return hexlit(s * v, suffix)


def table(name, wtype, wsuf, w, ntype, nsuf, n):
    rng = random.Random("%d/%s" % (SEED, name))
    print("static const struct narrow_%s %s[] = {" % (name[-2:], name))
    for op, a in cases(w, n, rng):
        x, y, z = a
        res = [result(op, a, n, mo) for mo in (RN, RZ, RU, RD)]
        inex = sum(1 << i for i, r in enumerate(res) if r[2])
        print("\t{ %d, { %s, %s, %s }, { %s }, %#x }," % (
            op, hexlit(x, wsuf), hexlit(y, wsuf), hexlit(z, wsuf),
            ", ".join(reslit(r, ntype, nsuf) for r in res), inex))
    print("};\n")


def main():
    print("/* Generated by gen_narrow_cases.py - do not edit. */")
    print("/* op(in) exact, rounded once in RN, RZ, RU, RD; inexact bits. */")
    print()
    for tag, wt, nt in (("fd", "double", "float"),
                        ("fl", "long double", "float"),
                        ("dl", "long double", "double")):
        print("struct narrow_%s { int op; %s in[3]; %s out[4]; "
              "unsigned char inexact; };" % (tag, wt, nt))
    print()
    table("narrow_fd", "double", "", D, "float", "f", F)
    print("#if LDBL_MANT_DIG >= 64")
    table("narrow_fl", "long double", "L", X, "float", "f", F)
    table("narrow_dl", "long double", "L", X, "double", "", D)
    print("#endif")


if __name__ == "__main__":
    main()
