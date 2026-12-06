#
# Copyright (c) 2026 The aiBSD contributors
# All rights reserved.
#
# SPDX-License-Identifier: BSD-2-Clause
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
# THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.
#

"""One generated output for every port: each port's run merged in.

A NetBSD target's CMake configuration ([cmake.NAME] with merge) is run
once per MACHINE_ARCH, and the ports' outputs differ in little: the
configured triple, a source a port has in assembly.  The output keeps
one tree for all of them:

  - a Makefile is every port's, the lines that differ under
    conditions on IMPORT_ARCH, one branch per different text:

        .if ${IMPORT_ARCH} == "x86_64"
        SRCS+=		blake3_sse2_x86-64_unix.S
        .endif	# IMPORT_ARCH

    The output's Makefile.inc sets IMPORT_ARCH: the port, MACHINE_ARCH,
    or in a compat build (MLIBDIR) the port its libraries are for, as
    the compat build names it (compat/<port>/<compat>/bsd.<compat>.mk:
    LLVM_MACHINE_ARCH, beside XORG_MACHINE_ARCH and the others);

  - a kept file is the same for every port, except those the
    configuration names (per_arch), kept per port in kept-<arch>/;

  - the file `arches' lists the ports merged, in the order their
    branches take.

A port's run projects the tree to each other port's own output
(project()), then merges them all again with its new one (merge()),
so a port run again replaces its own lines and keeps the others'.
"""

import difflib
import os
import re
import shutil

ARCHES = 'arches'
VAR = 'IMPORT_ARCH'
ENDIF = '.endif\t# ' + VAR
# Read in the form outputs had before (MACHINE_ARCH) too.
_ENDIFS = (ENDIF, '.endif\t# MACHINE_ARCH')
_COND = re.compile(r'\.(if|elif) (\$\{(?:IMPORT|MACHINE)_ARCH\} == "\w+"'
                   r'(?: \|\| \$\{(?:IMPORT|MACHINE)_ARCH\} == "\w+")*)$')
# A port's own directory of kept files.
KEPT_MD = 'kept-'


class MergeError(Exception):
    pass


def is_makefile(path):
    n = os.path.basename(path)
    return n == 'Makefile' or n.endswith('.mk')


def project(lines, arch):
    """ARCH's own lines of a merged Makefile's LINES."""
    out, take = [], None
    for ln in lines:
        m = _COND.match(ln)
        if m:
            if (m[1] == 'if') != (take is None):
                raise MergeError('%s out of place' % ln)
            take = arch in re.findall(r'"(\w+)"', m[2])
            continue
        if ln in _ENDIFS:
            if take is None:
                raise MergeError('%s out of place' % ln)
            take = None
            continue
        if take is None or take:
            out.append(ln)
    if take is not None:
        raise MergeError('a condition on the port without its end')
    return out


def _balanced(lines):
    """Whether LINES open and close as many conditionals and loops, and
    hold no .else or .elif of a conditional they do not open."""
    depth = {'if': 0, 'for': 0}
    for ln in lines:
        m = re.match(r'\.\s*(if|ifdef|ifndef|ifmake|ifnmake|elif\w*|else|'
                     r'endif|for|endfor)\b', ln)
        if not m:
            continue
        w = m[1]
        if w.startswith('el'):
            if depth['if'] == 0:
                return False
        elif w.startswith('end'):
            depth[w[3:]] -= 1
            if depth[w[3:]] < 0:
                return False
        else:
            depth['for' if w == 'for' else 'if'] += 1
    return depth == {'if': 0, 'for': 0}


def merge(versions):
    """One Makefile of VERSIONS, [(arch, lines)] in branch order: the
    lines every port has in common once, the others under conditions."""
    for _, ls in versions:
        for ln in ls:
            if _COND.match(ln) or ln in _ENDIFS:
                raise MergeError('a port\'s own Makefile has %s' % ln)
    base = versions[0][1]
    maps = []
    for _, ls in versions[1:]:
        sm = difflib.SequenceMatcher(None, base, ls, autojunk=False)
        m = {}
        for i, j, n in sm.get_matching_blocks():
            for k in range(n):
                m[i + k] = j + k
        maps.append(m)
    anchors = [i for i in range(len(base)) if all(i in m for m in maps)]
    out, prev = [], [0] * len(versions)
    for i in anchors + [None]:
        if i is None:
            pos = [len(ls) for _, ls in versions]
        else:
            pos = [i] + [m[i] for m in maps]
        chunks = [tuple(versions[k][1][prev[k]:pos[k]])
                  for k in range(len(versions))]
        if all(c == chunks[0] for c in chunks):
            out.extend(chunks[0])
        else:
            groups = {}
            for (arch, _), c in zip(versions, chunks):
                if c:
                    groups.setdefault(c, []).append(arch)
            word = '.if'
            for c, arches in groups.items():
                if not _balanced(c):
                    raise MergeError('the ports differ in part of a '
                                     'conditional or loop: %s' % c[0])
                out.append('%s %s' % (word, ' || '.join(
                    '${%s} == "%s"' % (VAR, a) for a in arches)))
                out.extend(c)
                word = '.elif'
            out.append(ENDIF)
        if i is not None:
            out.append(base[i])
            prev = [p + 1 for p in pos]
    return out


def read_arches(out):
    """The ports merged into OUT, or None if it is no merged output."""
    try:
        with open(os.path.join(out, ARCHES)) as f:
            return f.read().split()
    except FileNotFoundError:
        return None


def _files(top):
    """Relative paths of the files under TOP, but the ports' own kept
    files and the list of ports."""
    res = set()
    for d, dirs, names in os.walk(top):
        rel = os.path.relpath(d, top)
        if rel == '.':
            dirs[:] = [x for x in dirs if not x.startswith(KEPT_MD)]
        for n in names:
            p = os.path.normpath(os.path.join(rel, n))
            if p != ARCHES:
                res.add(p)
    return res


def _read(path):
    with open(path, 'rb') as f:
        return f.read()


def merge_tree(out, new, arch, dest):
    """Write to DEST the merged output of OUT (merged, or absent) with
    NEW, ARCH's own output (its per-port kept files in kept-ARCH/)."""
    arches = read_arches(out) if os.path.isdir(out) else None
    if arches is None:
        arches = []
    order = arches if arch in arches else arches + [arch]
    others = [a for a in order if a != arch]
    if not others:
        shutil.copytree(new, dest, symlinks=True)
    else:
        have, got = _files(out), _files(new)
        if have != got:
            raise MergeError('%s has files the merged ports have not: %s; '
                             'they have what it has not: %s' % (
                                 arch, ' '.join(sorted(got - have)) or '-',
                                 ' '.join(sorted(have - got)) or '-'))
        differ = []
        for p in sorted(got):
            os.makedirs(os.path.join(dest, os.path.dirname(p)),
                        exist_ok=True)
            mine = _read(os.path.join(new, p))
            theirs = _read(os.path.join(out, p))
            if is_makefile(p):
                old = theirs.decode().split('\n')
                vs = []
                for a in order:
                    ls = (mine.decode().split('\n') if a == arch
                          else project(old, a))
                    vs.append((a, ls))
                try:
                    data = '\n'.join(merge(vs)).encode()
                except MergeError as e:
                    raise MergeError('%s: %s' % (p, e))
            elif mine != theirs:
                differ.append(p)
                continue
            else:
                data = mine
            with open(os.path.join(dest, p), 'wb') as f:
                f.write(data)
            shutil.copymode(os.path.join(new, p), os.path.join(dest, p))
        if differ:
            raise MergeError('%s differs from the merged ports in %s: '
                             'name the kept files that are per port in '
                             'per_arch' % (arch, ' '.join(differ)))
        for a in others:
            d = os.path.join(out, KEPT_MD + a)
            if os.path.isdir(d):
                shutil.copytree(d, os.path.join(dest, KEPT_MD + a),
                                symlinks=True)
        d = os.path.join(new, KEPT_MD + arch)
        if os.path.isdir(d):
            shutil.copytree(d, os.path.join(dest, KEPT_MD + arch),
                            symlinks=True)
    with open(os.path.join(dest, ARCHES), 'w') as f:
        f.write(' '.join(order) + '\n')
