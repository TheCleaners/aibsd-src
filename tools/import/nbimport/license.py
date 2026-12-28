"""License classification of imported files, by SPDX tag.

A file's license is the first SPDX-License-Identifier in its first 40
lines.  Without one, a permissive notice ("Permission is hereby
granted" (MIT), "Redistribution and use" (BSD), "Permission to use,
copy, modify" (ISC, HPND and the old X11 notices)) or a GPL notice
there decides, and one that names NCSA's license ("University of
Illinois Open Source License") or the Apache License 2.0 stands for its
tag.  GPL text and a permissive notice together mean GPL
(permissive parts in a GPL file), unless the text offers the GPL as an
alternative ("Alternatively").

A license is permissive if one of its OR alternatives is made only of
permissive licenses: `GPL-2.0 OR MIT' is permissive, `GPL-2.0 AND MIT'
is not.  Which SPDX ids are permissive is the project's choice
(import.conf, [license] permissive).

Classes: permissive; gpl (a GPL family license, no permissive
alternative); gpl-syscall-note (GPL with the Linux syscall note: uapi
headers); other (some other license, no permissive alternative);
unknown (no tag, no recognizable notice).  Files of every class but
permissive are reported; gpl, gpl-syscall-note and other files fail
the check unless allowlisted.
"""

import os
import re

HEAD_LINES = 40

_SPDX = re.compile(r'.*SPDX-License-Identifier:[ \t]*')
# What closes the comment around a tag: */, -->, and the right edge of
# a boxed comment (LLVM's `|* SPDX-License-Identifier: ...  *|').
_COMMENT_END = re.compile(r'[ \t]*(\*/|-->|\*\|).*$')
_GPL_TEXT = re.compile(r'GNU General Public License')
_PERM_TEXT = re.compile(r'Permission is hereby granted|Redistribution and use|'
                        r'Permission to use, copy, modify')
# Notices that name a license, and its SPDX id; matched in the head as
# one line, without the comment's edges.
_NAMED = ((re.compile(r'University of Illinois Open Source License'), 'NCSA'),
          (re.compile(r'under the Apache License, Version 2\.0'),
           'Apache-2.0'))
_OR = re.compile(r'[ \t]+OR[ \t]+|[ \t]+or[ \t]+')
_GPL_ID = re.compile(r'GPL')
_AND = re.compile(r'[ \t]+AND[ \t]+|[ \t]+and[ \t]+')


def license_of(data):
    """The license DATA (a file's bytes) declares: its SPDX expression,
    or '(permissive notice)', '(GPL notice)' or '-'."""
    spdx = ''
    gpl = perm = alt = False
    lines = data.split(b'\n')
    if lines and lines[-1] == b'':
        lines.pop()
    for raw in lines[:HEAD_LINES]:
        line = raw.decode('latin-1')
        if spdx == '' and 'SPDX-License-Identifier:' in line:
            s = _SPDX.sub('', line, count=1)
            s = _COMMENT_END.sub('', s, count=1)
            spdx = s.rstrip(' \t.')     # no SPDX expression ends in '.'
        if _GPL_TEXT.search(line):
            gpl = True
        if _PERM_TEXT.search(line):
            perm = True
        if 'Alternatively' in line:
            alt = True
    if spdx:
        return spdx
    if perm and gpl and not alt:
        return '(GPL notice)'
    if perm:
        return '(permissive notice)'
    if gpl:
        return '(GPL notice)'
    head = re.sub(r'[\s*#/;]+', ' ', b' '.join(
        lines[:HEAD_LINES]).decode('latin-1'))
    for pat, spdx in _NAMED:
        if pat.search(head):
            return spdx
    return '-'


class Classifier:

    def __init__(self, permissive):
        self._term = re.compile('(?:%s)' % '|'.join(permissive))

    def permissive_term(self, term):
        term = re.sub(r'[ \t]+', ' ', re.sub(r'[()]', '', term)).strip()
        return self._term.fullmatch(term) is not None

    def classify(self, lic):
        if lic == '(permissive notice)':
            return 'permissive'
        if lic == '(GPL notice)':
            return 'gpl'
        if lic == '-':
            return 'unknown'
        for alt in _OR.split(lic):
            if all(self.permissive_term(t) for t in _AND.split(alt)):
                return 'permissive'
        if 'Linux-syscall-note' in lic:
            return 'gpl-syscall-note'
        if _GPL_ID.search(lic):
            return 'gpl'
        return 'other'


def read_allowlist(path):
    allowed = set()
    if path:
        with open(path) as f:
            for line in f:
                line = re.sub(r'[ \t\n]', '', line.split('#', 1)[0])
                if line:
                    allowed.add(line)
    return allowed


def built_files(objdirs, under):
    """The files a build read, from the dependency files (*.d) in the
    object directories OBJDIRS (searched recursively): sources and the
    headers they included, those below the directory UNDER only,
    sorted, each once."""
    under = os.path.realpath(under) + os.sep
    seen = set()
    for top in objdirs:
        for d, _, names in os.walk(top):
            for n in names:
                if not n.endswith('.d'):
                    continue
                with open(os.path.join(d, n), errors='replace') as f:
                    text = f.read().replace('\\\n', ' ')
                for line in text.splitlines():
                    _, sep, deps = line.partition(':')
                    if not sep:
                        continue
                    for w in deps.split():
                        p = os.path.realpath(os.path.join(d, w))
                        if p.startswith(under) and os.path.isfile(p):
                            seen.add(p)
    return sorted(seen)


def report(files, permissive, allowlist=None):
    """Classify FILES.  Returns (lines, counts, ok): one tab-separated
    line per file that is not permissive (class, file, license, and
    `(allowed)' for an allowed GPL file), the count per class, and
    whether every GPL file is allowed."""
    c = Classifier(permissive)
    allowed = read_allowlist(allowlist)
    lines, counts, ok = [], {}, True
    for f in files:
        with open(f, 'rb') as fp:
            data = fp.read()
        lic = license_of(data)
        cls = c.classify(lic)
        counts[cls] = counts.get(cls, 0) + 1
        if cls == 'permissive':
            continue
        if cls == 'gpl-syscall-note':
            cls = 'gpl'
        mark = ''
        if cls in ('gpl', 'other'):
            if f in allowed:
                mark = '\t(allowed)'
            else:
                ok = False
        lines.append('%s\t%s\t%s%s' % (cls, f, lic, mark))
    return lines, counts, ok
