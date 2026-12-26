#!/usr/bin/env python3
#
# Copyright (c) 2026 The aiBSD contributors
# All rights reserved.
#
# SPDX-License-Identifier: BSD-2-Clause
#
"""Generate ulp_cases.h, the reference table for t_ulp.

Run by hand when the function list changes (never by the build):

    python3 -I gen_ulp_cases.py [--core-math DIR] > ulp_cases.h

Every expected value is the correctly rounded result in each of the
four rounding modes, computed with MPFR (through ctypes, so any MPFR
4.2 or later works) with the target format's precision and exponent
range, subnormals included.  Inputs per function and format:

  - special values (zeros, infinities, NaN, extremes, domain edges);
  - for binary64, a seeded sample of the CORE-MATH worst-case inputs
    (the hardest known cases for correct rounding) when --core-math
    points at a CORE-MATH checkout;
  - the hardest of SEARCH random inputs: those whose exact result lies
    closest to a rounding boundary;
  - log-uniform random inputs over the function's domain.

The output is deterministic for a given MPFR, seed and CORE-MATH tree.
"""

import argparse
import ctypes
import ctypes.util
import fractions
import math
import os
import random
import sys

SEED = 20261215
SEARCH = 1 << 14        # random candidates screened for hardness
NHARD = 24              # hardest of those kept
NWORST = 24             # CORE-MATH worst cases kept (binary64)
NRANDOM = 24            # plain log-uniform inputs

# --- MPFR through ctypes ---------------------------------------------------

_lib = ctypes.util.find_library("mpfr")
if _lib is None:
    sys.exit("gen_ulp_cases: libmpfr not found")
mpfr = ctypes.CDLL(_lib)


class _Mpfr(ctypes.Structure):
    _fields_ = [("prec", ctypes.c_long), ("sign", ctypes.c_int),
                ("exp", ctypes.c_long), ("d", ctypes.c_void_p)]


P = ctypes.POINTER(_Mpfr)
RNDN, RNDZ, RNDU, RNDD = 0, 1, 2, 3
# Order used in the table: FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD,
# FE_DOWNWARD.
MODES = (RNDN, RNDZ, RNDU, RNDD)

for name, args, res in [
        ("mpfr_init2", [P, ctypes.c_long], None),
        ("mpfr_clear", [P], None),
        ("mpfr_set_str", [P, ctypes.c_char_p, ctypes.c_int, ctypes.c_int],
         ctypes.c_int),
        ("mpfr_get_str", [ctypes.c_char_p, ctypes.POINTER(ctypes.c_long),
                          ctypes.c_int, ctypes.c_size_t, P, ctypes.c_int],
         ctypes.c_void_p),
        ("mpfr_free_str", [ctypes.c_void_p], None),
        ("mpfr_set_emin", [ctypes.c_long], ctypes.c_int),
        ("mpfr_set_emax", [ctypes.c_long], ctypes.c_int),
        ("mpfr_get_emin", [], ctypes.c_long),
        ("mpfr_get_emax", [], ctypes.c_long),
        ("mpfr_check_range", [P, ctypes.c_int, ctypes.c_int], ctypes.c_int),
        ("mpfr_subnormalize", [P, ctypes.c_int, ctypes.c_int], ctypes.c_int),
        ("mpfr_nan_p", [P], ctypes.c_int),
        ("mpfr_inf_p", [P], ctypes.c_int),
        ("mpfr_zero_p", [P], ctypes.c_int),
        ("mpfr_signbit", [P], ctypes.c_int),
        ("mpfr_set_d", [P, ctypes.c_double, ctypes.c_int], ctypes.c_int),
        ("mpfr_get_d", [P, ctypes.c_int], ctypes.c_double),
        ("mpfr_get_exp", [P], ctypes.c_long),
        ("mpfr_set_prec", [P, ctypes.c_long], None),
        ("mpfr_prec_round", [P, ctypes.c_long, ctypes.c_int], ctypes.c_int),
        ("mpfr_set", [P, P, ctypes.c_int], ctypes.c_int),
]:
    f = getattr(mpfr, name)
    f.argtypes = args
    f.restype = res


def _fn(name, nargs):
    f = getattr(mpfr, "mpfr_" + name)
    f.argtypes = [P] + [P] * nargs + [ctypes.c_int]
    f.restype = ctypes.c_int
    return f


def _fn_si(name):
    f = getattr(mpfr, "mpfr_" + name)
    f.argtypes = [P, P, ctypes.c_long, ctypes.c_int]
    f.restype = ctypes.c_int
    return f


class Var:
    def __init__(self, prec):
        self.v = _Mpfr()
        mpfr.mpfr_init2(ctypes.byref(self.v), prec)

    @property
    def p(self):
        return ctypes.byref(self.v)

    def __del__(self):
        mpfr.mpfr_clear(ctypes.byref(self.v))


# --- formats ----------------------------------------------------------------

class Fmt:
    def __init__(self, tag, ctype, prec, emin, emax, suffix):
        self.tag, self.ctype, self.prec = tag, ctype, prec
        self.emin, self.emax, self.suffix = emin, emax, suffix

    # MPFR exponents: value = 0.1xxx * 2^e, so the largest finite has
    # e = emax and the smallest subnormal has e = emin - prec + 1 + ...
    def mpfr_emin(self):
        return self.emin - self.prec + 2

    def mpfr_emax(self):
        return self.emax + 1


BINARY32 = Fmt("f", "float", 24, -126, 127, "")
BINARY64 = Fmt("d", "double", 53, -1022, 1023, "")
BINARY80 = Fmt("l", "long double", 64, -16382, 16383, "L")
BINARY128 = Fmt("l", "long double", 113, -16382, 16383, "L")
FORMATS = (BINARY32, BINARY64, BINARY80, BINARY128)
# long double tables are guarded by the format they were computed for
GUARD = {BINARY80: "LDBL_MANT_DIG == 64", BINARY128: "LDBL_MANT_DIG == 113"}
SUFFIX = {BINARY32: "f", BINARY64: "", BINARY80: "l", BINARY128: "l"}


def to_c(fmt, var):
    """Exact C literal for an MPFR value of the format."""
    if mpfr.mpfr_nan_p(var.p):
        return None
    neg = mpfr.mpfr_signbit(var.p) != 0
    s = "-" if neg else ""
    if mpfr.mpfr_inf_p(var.p):
        return s + "INFINITY"
    if mpfr.mpfr_zero_p(var.p):
        return s + "0x0p+0"
    e = ctypes.c_long()
    raw = mpfr.mpfr_get_str(None, ctypes.byref(e), 16, 0, var.p, RNDN)
    digits = ctypes.cast(raw, ctypes.c_char_p).value.decode()
    mpfr.mpfr_free_str(raw)
    digits = digits.lstrip("-").rstrip("0") or "0"
    return "%s0x0.%sp%+d%s" % (s, digits, 4 * e.value, fmt.suffix)


def frac_of(fmt, var):
    """The value as a Fraction (finite values only)."""
    lit = to_c(fmt, var)
    neg = lit.startswith("-")
    lit = lit.lstrip("-")
    mant, exp = lit[4:].split("p")
    num = int(mant, 16) if mant else 0
    v = fractions.Fraction(num, 16 ** len(mant)) * \
        fractions.Fraction(2) ** int(exp)
    return -v if neg else v


def setin(fmt, var, text):
    """Set var from a decimal/hex string or special name, exactly."""
    t = text.strip().lower()
    sign = -1.0 if t.startswith("-") else 1.0
    t = t.lstrip("+-")
    if t in ("inf", "infinity"):
        mpfr.mpfr_set_d(var.p, sign * math.inf, RNDN)
        return True
    if t in ("nan", "qnan"):
        mpfr.mpfr_set_d(var.p, math.nan, RNDN)
        return True
    if t == "snan":
        return False
    r = mpfr.mpfr_set_str(var.p, text.strip().encode(), 0, RNDN)
    return r == 0


class Ctx:
    """Exponent range of a format while computing in it."""

    def __init__(self, fmt):
        self.fmt = fmt

    def __enter__(self):
        self.old = (mpfr.mpfr_get_emin(), mpfr.mpfr_get_emax())
        mpfr.mpfr_set_emin(self.fmt.mpfr_emin())
        mpfr.mpfr_set_emax(self.fmt.mpfr_emax())

    def __exit__(self, *a):
        mpfr.mpfr_set_emin(self.old[0])
        mpfr.mpfr_set_emax(self.old[1])


def compute(fmt, fn, args, rnd):
    """Correctly rounded fn(args) in fmt and mode rnd."""
    rop = Var(fmt.prec)
    with Ctx(fmt):
        t = fn(rop, args, rnd)
        t = mpfr.mpfr_check_range(rop.p, t, rnd)
        mpfr.mpfr_subnormalize(rop.p, t, rnd)
    return rop


def hardness(fmt, fn, args):
    """How close the exact result is to a rounding boundary, as a
    fraction of an ulp (smaller is harder); None if not finite."""
    hi = Var(fmt.prec + 64)
    t = fn(hi, args, RNDN)
    if t == 0 or mpfr.mpfr_nan_p(hi.p) or mpfr.mpfr_inf_p(hi.p) or \
            mpfr.mpfr_zero_p(hi.p):
        return None
    e = mpfr.mpfr_get_exp(hi.p)
    lit = to_c(BINARY64, hi)  # digits only; format unused for finite
    mant = lit.lstrip("-")[4:].split("p")[0]
    bits = bin(int(mant, 16))[2:]      # leading bit is the 1 of 0.1xxx
    # bits after the format's precision (subnormals: fewer kept bits)
    keep = fmt.prec - max(0, (fmt.emin + 1) - e)
    if keep <= 0:
        return None
    tail = bits[keep:keep + 64].ljust(64, "0")
    x = int(tail, 2) / 2.0 ** 64       # position within the ulp
    return min(abs(x), abs(x - 0.5), abs(1 - x))


# --- functions --------------------------------------------------------------

def uni(name):
    f = _fn(name, 1)
    return lambda rop, a, rnd: f(rop.p, a[0].p, rnd)


def bi(name):
    f = _fn(name, 2)
    return lambda rop, a, rnd: f(rop.p, a[0].p, a[1].p, rnd)


def powr_():
    # C23 F.10 p14: a NaN argument gives a NaN unless a rule says
    # otherwise, and F.10.4.7's powr(+1, y) = 1 is for finite y only;
    # MPFR's powr keeps pow's powr(1, NaN) = 1.
    f = _fn("powr", 2)

    def ev(rop, a, rnd):
        if mpfr.mpfr_nan_p(a[0].p) or mpfr.mpfr_nan_p(a[1].p):
            mpfr.mpfr_set_nan(rop.p)
            return 0
        return f(rop.p, a[0].p, a[1].p, rnd)
    return ev


def rsqrt_():
    # C23 F.10.4.9: rsqrt(+-0) is +-inf; MPFR's rec_sqrt gives +inf for
    # -0 (its own convention), so zeros are handled here.
    f = _fn("rec_sqrt", 1)

    def ev(rop, a, rnd):
        if mpfr.mpfr_zero_p(a[0].p):
            neg = mpfr.mpfr_signbit(a[0].p) != 0
            mpfr.mpfr_set_d(rop.p, -math.inf if neg else math.inf, RNDN)
            return 0
        return f(rop.p, a[0].p, rnd)
    return ev


def lgamma_():
    # MPFR's stores the sign too; the result is log|gamma(x)|.
    f = mpfr.mpfr_lgamma
    f.argtypes = [P, ctypes.POINTER(ctypes.c_int), P, ctypes.c_int]
    f.restype = ctypes.c_int
    sign = ctypes.c_int()
    return lambda rop, a, rnd: f(rop.p, ctypes.byref(sign), a[0].p, rnd)


def atan2_(name):
    f = _fn(name, 2)         # MPFR order: atan2(y, x)
    return lambda rop, a, rnd: f(rop.p, a[0].p, a[1].p, rnd)


# (C name, MPFR evaluator, arity, input domains, core-math dir)
# Domains: list of (lo, hi) magnitudes or signed intervals for random
# log-uniform sampling; "pm" = both signs.
FUNCS = [
    ("acos", uni("acos"), 1, [(-1, 1)], "acos"),
    ("asin", uni("asin"), 1, [(-1, 1)], "asin"),
    ("atan", uni("atan"), 1, ["pm"], "atan"),
    ("cos", uni("cos"), 1, ["pm"], "cos"),
    ("sin", uni("sin"), 1, ["pm"], "sin"),
    ("tan", uni("tan"), 1, ["pm"], "tan"),
    ("cosh", uni("cosh"), 1, [(-720, 720)], "cosh"),
    ("sinh", uni("sinh"), 1, [(-720, 720)], "sinh"),
    ("tanh", uni("tanh"), 1, [(-40, 40)], "tanh"),
    ("acosh", uni("acosh"), 1, [(1, "max")], "acosh"),
    ("asinh", uni("asinh"), 1, ["pm"], "asinh"),
    ("atanh", uni("atanh"), 1, [(-1, 1)], "atanh"),
    ("exp", uni("exp"), 1, [(-750, 710)], "exp"),
    ("exp2", uni("exp2"), 1, [(-1080, 1024)], "exp2"),
    ("expm1", uni("expm1"), 1, [(-40, 710)], "expm1"),
    ("log", uni("log"), 1, [(0, "max")], "log"),
    ("log2", uni("log2"), 1, [(0, "max")], "log2"),
    ("log10", uni("log10"), 1, [(0, "max")], "log10"),
    ("log1p", uni("log1p"), 1, [(-1, "max")], "log1p"),
    ("cbrt", uni("cbrt"), 1, ["pm"], "cbrt"),
    ("sqrt", uni("sqrt"), 1, [(0, "max")], None),
    ("erf", uni("erf"), 1, [(-6, 6)], "erf"),
    ("erfc", uni("erfc"), 1, [(-6, 28)], "erfc"),
    ("cospi", uni("cospi"), 1, ["pm"], "cospi"),
    ("sinpi", uni("sinpi"), 1, ["pm"], "sinpi"),
    ("tanpi", uni("tanpi"), 1, ["pm"], "tanpi"),
    ("atan2", atan2_("atan2"), 2, ["pm", "pm"], "atan2"),
    ("hypot", bi("hypot"), 2, ["pm", "pm"], "hypot"),
    ("pow", bi("pow"), 2, [(0, "max"), (-4, 4)], "pow"),
]

# C23 additions (CORE-MATH in float and double; long double in
# lib/libm/src/s_c23l.c).
FUNCS_C23 = [
    ("acospi", uni("acospi"), 1, [(-1, 1)], "acospi"),
    ("asinpi", uni("asinpi"), 1, [(-1, 1)], "asinpi"),
    ("atanpi", uni("atanpi"), 1, ["pm"], "atanpi"),
    ("atan2pi", atan2_("atan2pi"), 2, ["pm", "pm"], "atan2pi"),
    ("exp10", uni("exp10"), 1, [(-50, 40)], "exp10"),
    ("exp10m1", uni("exp10m1"), 1, [(-50, 40)], "exp10m1"),
    ("exp2m1", uni("exp2m1"), 1, [(-160, 130)], "exp2m1"),
    ("log10p1", uni("log10p1"), 1, [(-1, "max")], "log10p1"),
    ("log2p1", uni("log2p1"), 1, [(-1, "max")], "log2p1"),
    ("rsqrt", rsqrt_(), 1, [(0, "max")], "rsqrt"),
    # C23's powr(x, y) = e^(y log x), base first as in Annex F and IEEE
    # 754 (7.12.7.7's synopsis has the parameter names swapped)
    ("powr", powr_(), 2, [(0, "max"), (-4, 4)], None),
]

# In float and double only.
FUNCS_GAMMA = [
    ("lgamma", lgamma_(), 1, [(-40, "max")], "lgamma"),
    ("tgamma", uni("gamma"), 1, [(-40, 36)], "tgamma"),
]


def _si(name):
    f = _fn_si(name)
    return lambda rop, a, rnd: f(rop.p, a[0].p, a[1], rnd)


# C23 functions of (x, long long n): (C name, MPFR evaluator, x domain,
# near-one kind).  "pow" puts x near 1 and "add" x near 0, with n
# chosen so that x^n or (1+x)^n stays finite: the only inputs where a
# huge n gives a result that is neither 0, 1 nor infinite.
FUNCS_N = [
    ("pown", _si("pow_si"), "pm", "pow"),
    ("rootn", _si("rootn_si"), "pm", None),
    ("compoundn", _si("compound_si"), (-1, "max"), "add"),
]
N_SPECIALS = [0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 17, -17,
              2**53 + 1, -(2**53 + 1), 2**62, 2**63 - 1, -2**63]


def rand_n(rng):
    """Half small exponents, half log-uniform up to 2^63, either sign."""
    if rng.random() < 0.5:
        n = rng.randint(1, 64)
    else:
        n = rng.getrandbits(rng.randint(7, 63)) | 1
    return -n if rng.random() < 0.5 else n


def near_one(fmt, rng, kind):
    """(x text, n) with x within 2^-k of 1 (pow) or of 0 (add) and
    n near m 2^k, so that the result is e^(+-m) roughly."""
    k = rng.randint(fmt.prec // 2, fmt.prec + 8)
    u = rng.getrandbits(fmt.prec - 1) | (1 << (fmt.prec - 1))
    sgn = rng.choice((-1, 1))
    d = fractions.Fraction(sgn * u, 1 << (fmt.prec - 1)) / (1 << k)
    x = (1 + d) if kind == "pow" else d
    m = fractions.Fraction(rng.randint(1, 1 << 20), 1 << 14)  # up to 64
    n = int(m * (1 << k)) * rng.choice((-1, 1))
    n = max(-2**63, min(2**63 - 1, n))
    if n == 0:
        n = 1
    # exact hex literal of x (at most prec + k + 1 bits: rounded below)
    num, den = x.numerator, x.denominator
    return "%s0x%xp-%d" % ("-" if num < 0 else "", abs(num),
                           den.bit_length() - 1), n


def n_literal(n):
    return "(-0x7fffffffffffffffLL - 1)" if n == -2**63 else "%dLL" % n


def cases_for_n(fmt, name, fn, xdom, kind, rng):
    seen = set()
    cases = []

    def add(xt, n):
        args = make_args(fmt, [xt])
        if args is None:
            return
        key = (to_c(fmt, args[0]) or "NAN", n_literal(n))
        if key in seen:
            return
        seen.add(key)
        res = [compute(fmt, fn, args + [n], r) for r in MODES]
        cases.append((key, [to_c(fmt, r) for r in res]))

    for sx in SPECIALS:
        for n in N_SPECIALS:
            add(special_text(fmt, sx), n)
    if kind:
        for _ in range(NHARD):
            xt, n = near_one(fmt, rng, kind)
            v = Var(fmt.prec)
            with Ctx(fmt):
                mpfr.mpfr_set_str(v.p, xt.encode(), 0, RNDN)
            xt = to_c(fmt, v).replace("L", "")
            if kind == "pow" and rng.random() < 0.5:
                xt = "-" + xt	# parity of n decides the sign
            add(xt, n)
    cand = []
    for _ in range(SEARCH // 4):
        xt, n = rand_in(fmt, rng, xdom), rand_n(rng)
        if xt is None:
            continue
        args = make_args(fmt, [xt])
        with Ctx(fmt):
            h = hardness(fmt, fn, args + [n])
        if h is not None:
            cand.append((h, xt, n))
    cand.sort(key=lambda c: c[0])
    for _, xt, n in cand[:NHARD]:
        add(xt, n)
    for _ in range(NRANDOM):
        xt = rand_in(fmt, rng, xdom)
        if xt is not None:
            add(xt, rand_n(rng))
    return cases
# binary64 domains where the binary32 ones are too narrow
DOMS64 = {
    "exp10": [(-330, 310)],
    "exp10m1": [(-330, 310)],
    "exp2m1": [(-1080, 1025)],
    "lgamma": [(-190, "max")],
    "tgamma": [(-190, 172)],
}
# long double domains (80-bit and binary128 share the exponent range);
# the third element is the lowest exponent sampled, so that the
# log-uniform inputs are not nearly all too small to matter
DOMSL = {
    "acospi": [(-1, 1, -40)],
    "asinpi": [(-1, 1, -40)],
    "atanpi": [("pm", -40)],
    "atan2pi": [("pm", -40), ("pm", -40)],
    "exp10": [(-4960, 4933, -40)],
    "exp10m1": [(-4960, 4933, -40)],
    "exp2m1": [(-16500, 16385, -40)],
    "log10p1": [(-1, "max", -40)],
    "log2p1": [(-1, "max", -40)],
    "rsqrt": [(0, "max")],
}

# Inputs that no random search finds.  hypotf: x^2 + y^2 = m^2 + 1 in units
# of the last place, where m is a float or the point halfway between two.
# In double, sum and root round to m itself, with nothing left to tell
# that the result is above it.
HARD = {
    "hypotf": [
        ["0x1.9cf666p+26", "0x1.282192p+23"],
        ["0x1.ca917ap+27", "0x1.894684p+22"],
        ["0x1.dfee1ap+26", "0x1.bd86dcp+22"],
        ["0x1.d06a38p+26", "0x1.43395cp+22"],
        ["0x1.b8f7b4p+26", "0x1.67d952p+23"],
        ["0x1.8983e2p+27", "0x1.341e84p+22"],
        ["0x1.8694a8p+26", "0x1.bce65cp+22"],
        ["0x1.3b1bb8p+26", "0x1.c667aep+23"],
    ],
}

SPECIALS = ["0", "-0", "inf", "-inf", "nan", "1", "-1", "0.5", "-0.5",
            "2", "-2", "MINSUB", "-MINSUB", "MINNORM", "-MINNORM",
            "MAX", "-MAX"]


def special_text(fmt, s):
    neg = s.startswith("-")
    b = s.lstrip("-")
    m = {"MINSUB": "0x1p%d" % (fmt.emin - fmt.prec + 1),
         "MINNORM": "0x1p%d" % fmt.emin,
         "MAX": "0x%sp%d" % ("1." + "f" * ((fmt.prec - 1 + 3) // 4),
                             fmt.emax)}.get(b, b)
    if b == "MAX":
        # exact largest finite value
        mant = (1 << fmt.prec) - 1
        m = "0x%xp%d" % (mant, fmt.emax - fmt.prec + 1)
    return ("-" if neg else "") + m


def mkval(fmt, m, e):
    """m (prec bits, leading 1) scaled so its leading bit is 2^e, with
    the bits a subnormal cannot hold cleared; returns (m, scale)."""
    if e < fmt.emin:
        drop = fmt.emin - e
        m = (m >> drop) << drop
    return m, e - fmt.prec + 1


def rand_in(fmt, rng, dom):
    """A random value of fmt in the domain, log-uniform in magnitude."""
    maxe = fmt.emax
    mine = fmt.emin - fmt.prec + 1
    if isinstance(dom, tuple) and dom[0] == "pm":	# ("pm", lowest exp)
        mine = max(mine, dom[1])
        dom = "pm"
    if dom == "pm":
        lo_e, hi_e, sgn = mine, maxe, rng.choice((-1, 1))
        e = rng.randint(lo_e, hi_e)
        m = rng.getrandbits(fmt.prec - 1) | (1 << (fmt.prec - 1))
        m, sc = mkval(fmt, m, e)
        return "%s0x%xp%d" % ("-" if sgn < 0 else "", m, sc)
    lo, hi = dom[0], dom[1]
    if len(dom) > 2:	# lowest exponent: skip the trivially tiny
        mine = max(mine, dom[2])
    if hi == "max":
        hi = fractions.Fraction(2) ** (maxe + 1)
        top_e = maxe
    else:
        top_e = int(math.floor(math.log2(max(abs(lo), abs(hi)))))
    # log-uniform magnitude below max(|lo|, |hi|), sign by interval
    e = rng.randint(mine, max(mine, top_e))
    m = rng.getrandbits(fmt.prec - 1) | (1 << (fmt.prec - 1))
    m, sc = mkval(fmt, m, e)
    v = fractions.Fraction(m) * fractions.Fraction(2) ** sc
    sgn = 1
    if lo < 0 and (hi <= 0 or rng.random() < 0.5):
        sgn = -1
    v *= sgn
    if v < lo or v > hi:
        return None
    s = "-" if v < 0 else ""
    return "%s0x%xp%d" % (s, m, sc)


def wc_inputs(cm, fmt, cdir, nargs, rng):
    if cm is None or cdir is None or fmt is not BINARY64:
        return []
    path = os.path.join(cm, "src", "binary64", cdir, cdir + ".wc")
    if not os.path.exists(path):
        return []
    lines = []
    with open(path) as fp:
        for ln in fp:
            ln = ln.split("#")[0].strip()
            if not ln or "nan" in ln.lower() or "inf" in ln.lower():
                continue
            parts = [p.strip() for p in ln.split(",")]
            if len(parts) != nargs:
                continue
            lines.append(parts)
    if len(lines) > NWORST:
        lines = rng.sample(lines, NWORST)
    return lines


def make_args(fmt, texts):
    out = []
    for t in texts:
        v = Var(fmt.prec)
        with Ctx(fmt):
            if not setin(fmt, v, t):
                return None
        out.append(v)
    return out


def cases_for(fmt, name, fn, nargs, doms, cdir, cm, rng):
    seen = set()
    cases = []

    def add(texts):
        args = make_args(fmt, texts)
        if args is None:
            return
        key = tuple(to_c(fmt, a) or "NAN" for a in args)
        if key in seen:
            return
        seen.add(key)
        res = [compute(fmt, fn, args, r) for r in MODES]
        cases.append((key, [to_c(fmt, r) for r in res]))

    if nargs == 1:
        for s in SPECIALS:
            add([special_text(fmt, s)])
    else:
        sp = ["0", "-0", "inf", "-inf", "nan", "1", "-1", "2", "0.5",
              "MINSUB", "MAX"]
        for a in sp:
            for b in sp:
                add([special_text(fmt, a), special_text(fmt, b)])

    for texts in HARD.get(name + SUFFIX[fmt], []):
        add(texts)

    for texts in wc_inputs(cm, fmt, cdir, nargs, rng):
        add(texts)

    # hardest of SEARCH random inputs
    cand = []
    for _ in range(SEARCH):
        texts = [rand_in(fmt, rng, d) for d in doms]
        if None in texts:
            continue
        args = make_args(fmt, texts)
        with Ctx(fmt):
            h = hardness(fmt, fn, args)
        if h is not None:
            cand.append((h, texts))
    cand.sort(key=lambda c: c[0])
    for _, texts in cand[:NHARD]:
        add(texts)

    n = 0
    while n < NRANDOM:
        texts = [rand_in(fmt, rng, d) for d in doms]
        if None in texts:
            continue
        add(texts)
        n += 1
    return cases


def emit(out, cm):
    w = out.write
    w("/* Generated by gen_ulp_cases.py - do not edit. */\n")
    w("/*\n * Correctly rounded results computed with MPFR %s;\n"
      % ctypes.cast(mpfr.mpfr_get_version(), ctypes.c_char_p)
      .value.decode())
    w(" * binary64 worst-case inputs sampled from CORE-MATH (MIT)%s.\n */\n"
      % ("" if cm else " (not used for this run)"))
    w("\n")
    for fmt in FORMATS:
        if fmt in GUARD:
            w("#if %s\n\n" % GUARD[fmt])
        funcs = FUNCS + FUNCS_C23
        if fmt not in GUARD:
            funcs = funcs + FUNCS_GAMMA
        for name, fn, nargs, doms, cdir in funcs:
            if fmt is BINARY64:
                doms = DOMS64.get(name, doms)
            elif fmt in (BINARY80, BINARY128):
                doms = DOMSL.get(name, doms)
            if fmt in GUARD:
                rng = random.Random("%d/%s%d/%s" % (SEED, fmt.tag, fmt.prec,
                                                    name))
            else:
                rng = random.Random("%d/%s/%s" % (SEED, fmt.tag, name))
            cases = cases_for(fmt, name, fn, nargs, doms, cdir, cm, rng)
            cname = name + SUFFIX[fmt]
            w("#define ULP_HAVE_%s\n" % cname)
            w("static const struct ulp_case%d_%s ulpc_%s[] = {\n"
              % (nargs, fmt.tag, cname))
            for key, res in cases:
                ins = ", ".join(k if k != "NAN" else "NAN" for k in key)
                outs = ", ".join(r if r is not None else "NAN" for r in res)
                w("\t{ { %s }, { %s } },\n" % (ins, outs))
            w("};\n\n")
        for name, fn, xdom, kind in FUNCS_N:
            rng = random.Random("%d/%s%d/%s" % (SEED, fmt.tag, fmt.prec,
                                                name))
            cases = cases_for_n(fmt, name, fn, xdom, kind, rng)
            cname = name + SUFFIX[fmt]
            w("#define ULP_HAVE_%s\n" % cname)
            w("static const struct ulp_casen_%s ulpc_%s[] = {\n"
              % (fmt.tag, cname))
            for key, res in cases:
                outs = ", ".join(r if r is not None else "NAN" for r in res)
                w("\t{ %s, %s, { %s } },\n" % (key[0], key[1], outs))
            w("};\n\n")
        if fmt in GUARD:
            w("#endif /* %s */\n\n" % GUARD[fmt])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--core-math", help="CORE-MATH checkout")
    a = ap.parse_args()
    mpfr.mpfr_get_version.restype = ctypes.c_void_p
    emit(sys.stdout, a.core_math)


if __name__ == "__main__":
    main()
