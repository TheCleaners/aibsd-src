#!/usr/bin/env python3
#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
# All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.
#
# SPDX-License-Identifier: BSD-2-Clause
"""Generate the header name tests from the standards' name lists.

names.list holds every name a header must provide (functions, macros,
constants, limits, types, structure tags and members, the PRI/SCN
family), as extracted from POSIX.1-2024 and C23.  Each becomes one
compile-time check in <mode>_<header>.c: a missing or hidden name
breaks the build.  One file per header, so a name only counts when its
own header provides it.  Names this system does not provide on purpose
or not yet are listed in names.exceptions with the reason; the
generator leaves them out and fails on an exception that no longer
matches a name.

names.protos holds the function declarations; each becomes a check
that the header declares the function with a compatible type.

names.hidden holds the names a header declares only as an extension.
The strict modes must hide them: each becomes a check that breaks the
build when the name shows (a macro is defined, an identifier is
declared, a tag has been used).

Run at import time only, never from the build:
  python3 gen_names.py [--probe "CC --sysroot=... "]
writes the *.c files and names.mk next to this script.  With --probe,
every excepted name not marked allowed is compiled once more in its
mode and the ones that now compile are reported, so their exception
lines can go.
"""
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

# Test modes: compiler flags and the name list each one covers.
MODES = {
    "posix2024": ("-std=c17 -D_POSIX_C_SOURCE=202405L", "posix"),
    "xopen800": ("-std=c17 -D_XOPEN_SOURCE=800", "posix"),
    "c23": ("-std=c23", "c23"),
}
TAGGED = ("structure", "union", "typedef")

# POSIX margin codes and the <unistd.h> macro that claims each option.
# A name's option field lists groups separated by spaces; a group of
# alternatives (A|B) is met when any of them is claimed.  CX, OB and OH
# are base requirements.  XSI is what the X/Open mode adds.  A macro of
# 0 claims the option too: its names must be there, support is decided
# at run time.
BASE_CODES = {"CX", "OB", "OH"}
OPTION_MACROS = {
    "ADV": "_POSIX_ADVISORY_INFO", "CPT": "_POSIX_CPUTIME",
    "DC": "_POSIX_DEVICE_CONTROL", "FSC": "_POSIX_FSYNC",
    "IP6": "_POSIX_IPV6", "MC1": "_POSIX_MAPPED_FILES",
    "ML": "_POSIX_MEMLOCK", "MLR": "_POSIX_MEMLOCK_RANGE",
    "MSG": "_POSIX_MESSAGE_PASSING", "PIO": "_POSIX_PRIORITIZED_IO",
    "PS": "_POSIX_PRIORITY_SCHEDULING", "RS": "_POSIX_RAW_SOCKETS",
    "RPI": "_POSIX_THREAD_ROBUST_PRIO_INHERIT",
    "RPP": "_POSIX_THREAD_ROBUST_PRIO_PROTECT",
    "SHM": "_POSIX_SHARED_MEMORY_OBJECTS", "SIO": "_POSIX_SYNCHRONIZED_IO",
    "SPN": "_POSIX_SPAWN", "SS": "_POSIX_SPORADIC_SERVER",
    "TCT": "_POSIX_THREAD_CPUTIME", "TPI": "_POSIX_THREAD_PRIO_INHERIT",
    "TPP": "_POSIX_THREAD_PRIO_PROTECT",
    "TPS": "_POSIX_THREAD_PRIORITY_SCHEDULING",
    "TSA": "_POSIX_THREAD_ATTR_STACKADDR",
    "TSS": "_POSIX_THREAD_ATTR_STACKSIZE",
    "TSH": "_POSIX_THREAD_PROCESS_SHARED",
    "TSP": "_POSIX_THREAD_SPORADIC_SERVER",
    "TYM": "_POSIX_TYPED_MEMORY_OBJECTS",
    "CD": "_POSIX2_C_DEV", "FR": "_POSIX2_FORT_RUN",
    "SD": "_POSIX2_SW_DEV", "UP": "_POSIX2_UPE", "UU": "_XOPEN_UUCP",
}


def load_claimed():
    """Option codes whose <unistd.h> macro is 0 or greater."""
    vals = {}
    root = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
    for f in ("sys/sys/unistd.h", "include/unistd.h"):
        with open(os.path.join(root, f)) as fh:
            for m in re.finditer(r"^#define\s+(_POSIX2?_\w+|_XOPEN_\w+)"
                                 r"\s+\(?(-?\d+)L?\)?", fh.read(), re.M):
                vals[m.group(1)] = int(m.group(2))
    claimed = set(BASE_CODES)
    for code, macro in OPTION_MACROS.items():
        if vals.get(macro, -1) >= 0:
            claimed.add(code)
    return claimed


def required(opt, mode, claimed):
    """Whether a name with option groups opt must be visible in mode."""
    have = claimed | {"XSI"} if mode == "xopen800" else claimed
    for group in opt:
        alts = group.split("|")
        unknown = [a for a in alts if a not in OPTION_MACROS and
                   a not in BASE_CODES and a != "XSI"]
        if unknown:
            sys.exit("unknown option code %s" % " ".join(unknown))
        if not any(a in have for a in alts):
            return False
    return True


def load_hidden():
    out = {}
    for line in open(os.path.join(HERE, "names.hidden")):
        line = line.rstrip("\n")
        if line and not line.startswith("#"):
            hdr, kind, name = line.split("\t")
            out.setdefault(hdr, []).append((kind, name))
    return out


def hide(kind, name, i):
    """C text that compiles only if the name is not there."""
    if kind == "macro":
        return f"#ifdef {name}\n#error \"{name} is visible\"\n#endif\n"
    if kind == "ident":
        # Conflicts with any declaration of the name.
        return f"static int {name} __attribute__((__unused__));\n"
    # A tag used with the other keyword conflicts with the header's.
    other = "union" if kind == "struct" else "struct"
    return f"typedef {other} {name} *h_{i};\n"


def load_protos():
    out = {}
    for line in open(os.path.join(HERE, "names.protos")):
        line = line.rstrip("\n")
        if line and not line.startswith("#"):
            hdr, name, opt, decl = line.split("\t")
            out.setdefault(hdr, []).append((name, opt.split(), decl))
    return out


def proto(name, decl, i):
    """C text that compiles only if the declaration has this type."""
    decl = re.sub(r"\b_Noreturn\s+", "", decl)
    ptr = re.sub(r"\b" + re.escape(name) + r"\s*\(", f"(*p_{i})(", decl, count=1)
    # An initializer, not __builtin_types_compatible_p: GCC folds the
    # const and noreturn attributes into the function type.
    return (f"#ifndef {name}\ntypedef {ptr};\n"
            f"static p_{i} q_{i} __attribute__((__unused__)) = &{name};\n"
            "#endif\n")


def load_names():
    out = []
    for line in open(os.path.join(HERE, "names.list")):
        line = line.rstrip("\n")
        if line and not line.startswith("#"):
            std, hdr, kind, name, opt = line.split("\t")
            out.append((std, hdr, kind, name, opt.split()))
    return out


def key_of(kind, name):
    if ":" in kind or kind in TAGGED:
        return kind + ":" + name
    return name


def check(kind, name, i):
    """C text that compiles only if the name is there."""
    if kind == "macro":
        return f"#ifndef {name}\n#error \"{name} is not defined\"\n#endif\n"
    if kind in ("structure", "union"):
        kw = "struct" if kind == "structure" else "union"
        return f"typedef char n_{i}[sizeof({kw} {name})];\n"
    if kind == "typedef":
        return f"typedef char n_{i}[sizeof({name})];\n"
    if kind.startswith("member:"):
        tag, mem = name.split(".")
        ty = {"member:structure": "struct " + tag,
              "member:union": "union " + tag, "member:typedef": tag}[kind]
        return f"typedef __typeof__((({ty} *)0)->{mem}) *n_{i};\n"
    if kind == "type" and name.startswith(("struct ", "union ")):
        # A pointer to an undeclared tag is valid C: take the size.
        return f"typedef char n_{i}[sizeof({name})];\n"
    if kind == "type":
        return f"typedef {name} *n_{i};\n"
    # func, const, limit: a function-like or object-like macro may stand
    # in for any of them; typeof takes an expression or a type name.
    return f"#ifndef {name}\ntypedef __typeof__({name}) *n_{i};\n#endif\n"


def load_exceptions():
    exc = {}
    path = os.path.join(HERE, "names.exceptions")
    for ln, line in enumerate(open(path), 1):
        line = line.rstrip("\n")
        if not line or line.startswith("#"):
            continue
        mode, hdr, item, status, why = line.split("\t", 4)
        exc[(mode, hdr, item)] = (status, why, ln)
    return exc


HEAD = """/*\t$NetBSD$\t*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 * Generated by gen_names.py from the {src} name list; do not edit.
 * Every check below breaks the build if <{hdr}> lacks a name it
 * must provide in this mode ({flags}), or shows an extension the
 * mode must hide.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

"""


def main():
    probe = None
    if len(sys.argv) > 2 and sys.argv[1] == "--probe":
        probe = sys.argv[2].split()
    exc = load_exceptions()
    hidden = load_hidden()
    protos = load_protos()
    claimed = load_claimed()
    used = set()
    items = {m: {} for m in MODES}   # mode -> headers -> {(kind, name)}
    for std, hdr, kind, name, opt in load_names():
        for mode, (_, mstd) in MODES.items():
            if std != mstd or (std == "posix" and
                               not required(opt, mode, claimed)):
                continue
            items[mode].setdefault(hdr, set()).add((kind, name))

    for f in os.listdir(HERE):
        if f.endswith(".c") and f.split("_", 1)[0] in MODES:
            os.unlink(os.path.join(HERE, f))
    mk = ["#\t$NetBSD$", "#", "# Copyright (c) 2026 The aiBSD contributors",
          "# SPDX-License-Identifier: BSD-2-Clause", "#",
          "# Generated by gen_names.py; do not edit.", ""]
    now_ok = []
    for mode, (flags, std) in MODES.items():
        srcs, byfile = [], {}
        for hdrs in sorted(items[mode]):
            fn = mode + "_" + re.sub(r"[^A-Za-z0-9]", "_",
                                     hdrs.split()[0][:-2]) + ".c"
            byfile.setdefault(fn, []).append(hdrs)
        for fn, hlist in sorted(byfile.items()):
            body, i, incs = [], 0, []
            for hdrs in hlist:
                inc = "".join(f"#include <{h}>\n" for h in hdrs.split())
                for kind, n in sorted(items[mode][hdrs]):
                    key = (mode, hdrs, key_of(kind, n))
                    if key in exc:
                        used.add(key)
                        if probe and exc[key][0] != "allowed" and \
                                probe_ok(probe, flags, inc, kind, n):
                            now_ok.append(key)
                        continue
                    body.append(check(kind, n, i))
                    i += 1
                incs.append(inc)
                if mode == "c23":
                    continue
                for j, (n, opt, decl) in enumerate(protos.get(hdrs, ())):
                    if not required(opt, mode, claimed):
                        continue
                    key = (mode, hdrs, "proto:" + n)
                    if key in exc:
                        used.add(key)
                        continue
                    body.append(proto(n, decl, j))
                for j, (kind, n) in enumerate(sorted(hidden.get(hdrs, ()))):
                    key = (mode, hdrs, "hide:" + n)
                    if key in exc:
                        used.add(key)
                        continue
                    body.append(hide(kind, n, j))
            if not body:
                continue
            if mode == "c23":
                body = ["#if (__STDC_VERSION__ - 0) >= 202311L\n"] + body + \
                       ["#endif\n"]
            src = "POSIX.1-2024" if std == "posix" else "C23"
            with open(os.path.join(HERE, fn), "w") as o:
                o.write(HEAD.format(src=src, hdr=hlist[0].split()[0],
                                    flags=flags))
                o.write("".join(dict.fromkeys("".join(incs).splitlines(True))))
                # Deprecated names (asctime, ctime) must still be there.
                o.write('#pragma GCC diagnostic ignored '
                        '"-Wdeprecated-declarations"\n')
                if mode != "c23":
                    # The hiding checks reuse names of library functions.
                    o.write('#pragma GCC diagnostic ignored "-Wshadow"\n')
                o.write("\n" + "".join(body))
                o.write(f"\nint names_{fn[:-2]};\n")
            srcs.append(fn)
        var = "NAMES_" + mode.upper()
        mk.append(f"{var}=\t" + " \\\n\t".join(srcs))
        mk.append(f".for f in ${{{var}}}")
        mk.append(f"COPTS.${{f}}+=\t{flags}")
        mk.append(".endfor")
        mk.append("")
    with open(os.path.join(HERE, "names.mk"), "w") as o:
        o.write("\n".join(mk))
    rc = 0
    for k in sorted(set(exc) - used):
        print("stale exception, line %d: %s" % (exc[k][2], "\t".join(k)),
              file=sys.stderr)
        rc = 1
    for k in now_ok:
        print("provided now, line %d: %s" % (exc[k][2], "\t".join(k)),
              file=sys.stderr)
        rc = 1
    return rc


def probe_ok(cc, flags, inc, kind, name):
    with tempfile.NamedTemporaryFile("w", suffix=".c") as t:
        t.write(inc + check(kind, name, 0) + "int x_;\n")
        t.flush()
        return subprocess.run(cc + flags.split() + ["-fsyntax-only", t.name],
                              capture_output=True).returncode == 0


if __name__ == "__main__":
    sys.exit(main())
