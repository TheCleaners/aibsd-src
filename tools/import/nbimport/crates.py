#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
"""Rust crates imported as they are published on crates.io.

A directory of crates has a crates.conf (TOML), a table per crate:

    [syn-2]                       a name of its own
    version = "2.0.87"
    sha256  = "25aa4c..."         of the archive crates.io serves, as
                                  Cargo.lock and meson's .wrap files
                                  record it
    crate   = "syn"               the crate's name, when the table's
                                  is not it
    license = "MIT OR Apache-2.0" as its Cargo.toml says

and each crate unpacked beside it as <crate>-<version>/, every file of
the archive byte for byte.  update() writes those directories and
verify() compares them, both from archives with the recorded checksum:
the ones in a directory, or downloaded.
"""

import hashlib
import io
import os
import re
import shutil
import tarfile
import tomllib
import urllib.request

URL = 'https://static.crates.io/crates/%s/%s/download'


def read(directory):
    """[(crate, version, sha256)] of DIRECTORY's crates.conf."""
    path = os.path.join(directory, 'crates.conf')
    with open(path, 'rb') as f:
        conf = tomllib.load(f)
    out = []
    for key, c in conf.items():
        if not isinstance(c, dict) or \
                set(c) - {'version', 'sha256', 'crate', 'license'} or \
                {'version', 'sha256', 'license'} - set(c):
            raise ValueError('%s: [%s]: version, sha256, license'
                             % (path, key))
        name = c.get('crate', key)
        if not re.fullmatch(r'[A-Za-z0-9_-]+', name) or \
                not re.fullmatch(r'[0-9][0-9A-Za-z.+-]*', c['version']):
            raise ValueError('%s: [%s]: bad name or version' % (path, key))
        out.append((name, c['version'], c['sha256']))
    return out


def archive(name, version, sha256, source=None):
    """{path: (contents, executable)} of a crate's archive."""
    fn = '%s-%s' % (name, version)
    data = None
    for ext in ('.crate', '.tar.gz') if source else ():
        p = os.path.join(source, fn + ext)
        if os.path.exists(p):
            with open(p, 'rb') as f:
                data = f.read()
            break
    else:
        if source:
            raise ValueError('%s has no %s.crate' % (source, fn))
        with urllib.request.urlopen(URL % (name, version)) as r:
            data = r.read()
    have = hashlib.sha256(data).hexdigest()
    if have != sha256:
        raise ValueError('%s: the archive has the SHA-256 %s, not %s'
                         % (fn, have, sha256))
    out = {}
    with tarfile.open(fileobj=io.BytesIO(data), mode='r:gz') as t:
        for m in t:
            if m.isdir():
                continue
            top, _, rel = m.name.partition('/')
            if not m.isfile() or top != fn or not rel or \
                    '..' in rel.split('/'):
                raise ValueError('%s: %s in the archive' % (fn, m.name))
            out[rel] = (t.extractfile(m).read(), bool(m.mode & 0o100))
    return out


def _tree(d):
    out = {}
    for root, _, files in os.walk(d):
        for f in files:
            p = os.path.join(root, f)
            with open(p, 'rb') as g:
                out[os.path.relpath(p, d)] = (
                    g.read(), bool(os.stat(p).st_mode & 0o100))
    return out


def verify(directory, source=None):
    """Differences between the crates and their archives, as lines."""
    out, names = [], {'crates.conf'}
    for name, version, sha in read(directory):
        fn = '%s-%s' % (name, version)
        names.add(fn)
        want = archive(name, version, sha, source)
        have = _tree(os.path.join(directory, fn))
        for p in sorted(set(want) | set(have)):
            if want.get(p) != have.get(p):
                out.append('%s\t%s/%s' % (
                    'missing' if p not in have else
                    'extra' if p not in want else 'changed', fn, p))
    out += ['extra\t' + e for e in sorted(os.listdir(directory))
            if e not in names and os.path.isdir(os.path.join(directory, e))]
    return out


def update(directory, source=None):
    """Write each crate that is missing or differs; its new names."""
    done = []
    for name, version, sha in read(directory):
        fn = '%s-%s' % (name, version)
        d = os.path.join(directory, fn)
        want = archive(name, version, sha, source)
        if _tree(d) == want:
            continue
        if os.path.isdir(d):
            shutil.rmtree(d)
        for p, (data, x) in want.items():
            f = os.path.join(d, p)
            os.makedirs(os.path.dirname(f), exist_ok=True)
            with open(f, 'wb') as g:
                g.write(data)
            os.chmod(f, 0o755 if x else 0o644)
        done.append(fn)
    return done
