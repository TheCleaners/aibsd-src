"""CMake reader: what a configured CMake build tree builds.

The caller configures upstream with CMake (the Ninja generator) and a
file-API query (query_dir()), with the command line recorded beside
the results; this reader then reads the reply.  If the tree has been
built, ninja's dependency log narrows the kept and built files below to
those the target's objects read; without it, every file of a build-tree
include directory counts.

    targets = read(builddir, srcroot)

For each library and program it gives a Target (desc.py) with:
  - sources: compiled sources, as paths relative to SRCROOT, the
    project's top (for LLVM, the llvm-project directory); an object
    library's sources are merged into the targets that use them;
  - langflags: per language (C, CXX, ASM), the flags of the target's
    compile group: fragments, -D definitions, -I directories;
  - libs, syslibs, ldflags: what it links with;
  - shlib_major/minor, static/shared;
  - kept: files the build reads from the build tree that are neither
    copies of source files nor made by a build-time command: the
    configured files (configure_file), kept with the import;
  - built: build-tree files it reads that a command makes at build
    time (tblgen output), and rules: the commands (desc.Rule).  The
    tools they run are read as targets too.  A rule's inputs come
    from ninja's deps log, so the tree must have been built.

Flags are kept as named sets (langflags): per language, the set most
of its sources share is named after the language (CXX); a source with
those flags and more has the extra ones as its Source.flags (a list);
a source without some of them (an object library built differently:
LLVM's BLAKE3) gets a set of its own, CXX_2, ..., named by
Source.group.

read(..., targets=[names]) reads those CMake targets and the
libraries they link with, not the whole tree.

A static and a shared CMake target that differ only in -fPIC and
build the same sources become one 'lib' target, as BSD make builds
both from one Makefile.

A build-tree include directory is replaced by the directory where the
build makes its built files (@O/<dir>), the kept directory for its
configured files (@K/<dir>), and the source directories its copied
headers come from.  Rule arguments write build-tree paths @B/<path>.
"""

import json
import os
import re
import subprocess

import shlex

from .desc import Source, Target
from .ninjagraph import (DROP, PIC, ReadError, _BOOKKEEPING, _Copies,  # noqa
                         _check_paths, _clean, _extra, _includes, _libname,
                         _mark, _ninja, _rule, _rule_args, add_sources,
                         common_flags, link_objects, link_only, set_version)

QUERIES = ('codemodel-v2', 'toolchains-v1', 'cache-v2', 'cmakeFiles-v1')


LANGS = ('C', 'CXX', 'ASM')


CMakeError = ReadError


def query_dir(builddir):
    """Create the file-API query in BUILDDIR, before configuring."""
    q = os.path.join(builddir, '.cmake', 'api', 'v1', 'query')
    os.makedirs(q, exist_ok=True)
    for name in QUERIES:
        open(os.path.join(q, name), 'a').close()


class Reply:

    def __init__(self, builddir):
        self.dir = os.path.join(builddir, '.cmake', 'api', 'v1', 'reply')
        try:
            idx = sorted(f for f in os.listdir(self.dir)
                         if f.startswith('index-'))[-1]
        except (FileNotFoundError, IndexError):
            raise CMakeError('%s: no file-API reply (configure with the '
                             'query first)' % builddir)
        self.index = self.load(idx)

    def load(self, name):
        with open(os.path.join(self.dir, name)) as f:
            return json.load(f)

    def object(self, kind):
        for r in self.index['objects']:
            if r['kind'] == kind:
                return self.load(r['jsonFile'])
        raise CMakeError('reply has no %s' % kind)


def _tokens(fragment):
    # CMake fragments are shell-quoted command line pieces.
    return shlex.split(fragment)


def _group_flags(g, copies, kept, built, target, warn):
    toks = []
    for f in g.get('compileCommandFragments', []):
        toks += _tokens(f['fragment'])
    toks = _clean(toks, copies.builddir)
    defs = ['-D' + d['define'] for d in g.get('defines', [])]
    incs = _includes([(i['path'], i.get('isSystem', False))
                      for i in g.get('includes', [])],
                     copies, kept, built, target, warn)
    return defs + incs + toks       # the order of CMake's Ninja rules


def _artifact(j, builddir):
    """The file a library builds.  For a versioned shared library the
    file API gives only the link name (libc++.so); ninja's graph has
    the symlink edge from the real file (libc++.so.1.0)."""
    arts = [a['path'] for a in j.get('artifacts', [])]
    name = arts[0] if arts else j.get('nameOnDisk', '')
    if j['type'] != 'SHARED_LIBRARY' or not name:
        return name
    for _ in range(3):
        r = subprocess.run(['ninja', '-C', builddir, '-t', 'query', name],
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                           text=True)
        lines = r.stdout.splitlines()
        if len(lines) < 3 or 'CMAKE_SYMLINK_LIBRARY' not in lines[1]:
            break
        name = lines[2].strip()
    return name


def _link_order(srcs, j, builddir, srcroot):
    """SRCS in the order the link takes their objects (ninja's edge for
    the target's file), which decides the order of static constructors
    and which copy of a COMDAT group is kept.  The file API lists a
    target's own sources before its object libraries'."""
    if not srcs:
        return srcs
    art = _artifact(j, builddir)
    objs = link_objects(builddir, art)
    if not objs:
        raise CMakeError('%s: no objects in the link of %s'
                         % (j['name'], art))

    def place(item):
        src = item[0]
        tag = '/CMakeFiles/%s.dir/' % src.owner
        at = None
        for i, o in enumerate(objs):
            o = '/' + o
            if tag not in o or not o.endswith('/' + src.name + '.o'):
                continue
            # CMake names the object by the source's path from the
            # owning target's source directory, '..' written '__'.
            if o[o.index(tag) + len(tag):-2] == src.objpath:
                at = i
                break
        if at is None:
            raise CMakeError('%s: no object for %s in the link'
                             % (j['name'], src.path))
        return at
    at = [place(x) for x in srcs]
    if len(set(at)) != len(at):
        raise CMakeError('%s: two sources matched to one object in the '
                         'link' % j['name'])
    return [x for _, x in sorted(zip(at, srcs), key=lambda y: y[0])]


def read(builddir, srcroot, warn=None, targets=None):
    """{target name: Target} for the libraries and programs of the
    configured build tree BUILDDIR, whose sources are under SRCROOT;
    with TARGETS, only those CMake targets and what they link with."""
    import sys
    warn = warn or (lambda m: print('cmake: %s' % m, file=sys.stderr))
    builddir = os.path.realpath(builddir)
    srcroot = os.path.realpath(srcroot)
    rep = Reply(builddir)
    cm = rep.object('codemodel')
    # Relative source paths are relative to the configured project's
    # top, which may be below SRCROOT (compiler-rt/lib/builtins).
    projtop = os.path.realpath(cm['paths']['source'])
    cfg = cm['configurations'][0]
    raw = {t['name']: rep.load(t['jsonFile']) for t in cfg['targets']}
    byid = {j['id']: n for n, j in raw.items()}
    tools = {}
    for n, j in raw.items():
        if j['type'] == 'EXECUTABLE':
            for a in j.get('artifacts', []):
                tools[os.path.normpath(os.path.join(builddir,
                                                    a['path']))] = n
    if targets is not None:
        want, todo = set(), list(targets)
        while todo:
            n = todo.pop()
            if n not in raw:
                raise CMakeError('no CMake target %s' % n)
            if n in want:
                continue
            want.add(n)
            if raw[n]['type'] in ('STATIC_LIBRARY', 'SHARED_LIBRARY',
                                  'EXECUTABLE', 'OBJECT_LIBRARY'):
                todo += [byid[d['id']] for d in raw[n].get('dependencies', [])
                         if raw[byid[d['id']]]['type'] in
                         ('STATIC_LIBRARY', 'SHARED_LIBRARY',
                          'OBJECT_LIBRARY')]
    else:
        want = set(raw)
    copies = _Copies(builddir, srcroot, warn)

    def objfile_owner(path):
        # <build>/.../CMakeFiles/<target>.dir/<source>.o
        m = re.search(r'/CMakeFiles/([^/]+)\.dir/', path)
        return m[1] if m else None

    def sources_of(j, kept, built, seen=()):
        """[(Source, language, flags)] of J, object libraries merged."""
        out = []
        groups = j.get('compileGroups', [])
        gflags = [_group_flags(g, copies, kept, built, j['name'], warn)
                  for g in groups]
        for s in j.get('sources', []):
            p = s['path']
            if not os.path.isabs(p):
                p = os.path.join(projtop if not s.get('isGenerated')
                                 else builddir, p)
            gi = s.get('compileGroupIndex')
            if gi is not None:
                if '/cmake_pch' in p:
                    raise CMakeError('%s: precompiled headers; configure '
                                     'with -DCMAKE_DISABLE_PRECOMPILE_'
                                     'HEADERS=ON' % j['name'])
                if not p.startswith(srcroot + '/'):
                    raise CMakeError('%s: source %s is not in the source '
                                     'tree' % (j['name'], p))
                rel = os.path.relpath(p, srcroot)
                src = Source(rel, os.path.basename(rel))
                src.owner = j['name']
                # Not part of the description: how the link names it.
                src.objpath = '/'.join(
                    '__' if c == '..' else c for c in os.path.relpath(
                        p, os.path.join(projtop, j['paths']['source']))
                    .split('/'))
                out.append((src, groups[gi]['language'], gflags[gi]))
            elif p.endswith('.o') and s.get('isGenerated'):
                owner = objfile_owner(p)
                if owner not in raw or raw[owner]['type'] != 'OBJECT_LIBRARY':
                    raise CMakeError('%s: object %s from no object library'
                                     % (j['name'], p))
                if owner in seen:
                    continue            # its sources are in already
                seen = seen + (owner,)
                have = {x[0].path for x in out}
                out += [x for x in sources_of(raw[owner], kept, built, seen)
                        if x[0].path not in have]
        return out

    def link_of(j):
        libs, kinds, syslibs, ldflags = [], {}, [], []
        for f in j.get('link', {}).get('commandFragments', []):
            role = f.get('role')
            for t in _tokens(f['fragment']):
                if role == 'libraries':
                    m = _libname(t) if not t.startswith('-') else None
                    if m:
                        libs.append(m[0])
                        if kinds.setdefault(m[0], m[1]) != m[1]:
                            raise CMakeError('%s: links lib%s both static '
                                             'and shared' % (j['name'], m[0]))
                    elif t.startswith('-l'):
                        syslibs.append(t[2:])
                    elif t.startswith(('-Wl,-rpath,', '-Wl,-rpath-link,')) \
                            and builddir in t:
                        continue                    # the build tree
                    else:
                        ldflags.append(t)
                elif role == 'flags':
                    if t in ('-shared', '-fuse-ld=lld', '-fdiagnostics-color',
                             '-Wl,--color-diagnostics'):
                        continue
                    if t.startswith(('-Wl,-rpath,', '-Wl,-rpath-link,')) \
                            and builddir in t:
                        continue
                    if builddir in t or srcroot in t:
                        raise CMakeError('%s: link flag %s names the trees'
                                         % (j['name'], t))
                    ldflags.append(t)
        # Repeats are kept (archives that need each other are listed
        # again), but not one right after another.
        def squeeze(xs):
            return [x for i, x in enumerate(xs) if i == 0 or xs[i - 1] != x]
        return (squeeze(libs), kinds, squeeze(syslibs),
                list(dict.fromkeys(ldflags)))

    rules = {}

    def add_rules(t):
        """T's rules; the tools they run, and any built inputs."""
        need, todo, more = [], list(t.built), set()
        while todo:
            f = todo.pop()
            if f in rules:
                r = rules[f]
            else:
                new = _rule(builddir, srcroot, f, tools)
                same = [x for x in rules.values() if (x.tool, x.cwd, x.args)
                        == (new.tool, new.cwd, new.args)]
                r = same[0] if same else new
                if same:
                    r.outputs.append(f)
                    r.inputs = list(dict.fromkeys(r.inputs + [
                        i for i in new.inputs if i != '@B/' + r.outputs[0]]))
                rules[f] = r
            if r not in need:
                need.append(r)
                more.add(r.tool)
                todo += [i[3:] for i in r.inputs if i.startswith('@B/')
                         and i[3:] not in t.built]
                t.built += [i[3:] for i in r.inputs if i.startswith('@B/')
                            and i[3:] not in t.built]
        t.rules = need
        return more

    out = {}
    while True:
        for k, t in _targets(raw, want, builddir, srcroot, copies, warn,
                             link_of, sources_of, done=out).items():
            if k in out:
                if out[k].rules or t.rules:
                    t.rules = []
                    out[k].rules = []       # read again below
                out[k] = _merge(out[k], t)
            else:
                out[k] = t
        more = set()
        for t in out.values():
            if t.built and not t.rules:
                more |= add_rules(t)
        if more <= want:
            break
        todo = list(more - want)
        while todo:
            n = todo.pop()
            if n in want:
                continue
            want.add(n)
            todo += [byid[d['id']] for d in raw[n].get('dependencies', [])
                     if raw[byid[d['id']]]['type'] in
                     ('STATIC_LIBRARY', 'SHARED_LIBRARY', 'OBJECT_LIBRARY')]
    _check_paths(out, builddir, srcroot, projtop)
    return out


def _targets(raw, want, builddir, srcroot, copies, warn, link_of,
             sources_of, done):
    out = {}
    for name, j in raw.items():
        if any(name in t.upstream_targets for t in done.values()):
            continue
        if name not in want or j['type'] not in (
                'STATIC_LIBRARY', 'SHARED_LIBRARY', 'EXECUTABLE'):
            continue
        kept, built = set(), set()
        srcs = _link_order(sources_of(j, kept, built), j, builddir, srcroot)
        lf = common_flags(srcs)
        if j['type'] == 'EXECUTABLE':
            key, t = name, Target('prog', j.get('nameOnDisk') or name)
        else:
            art = _artifact(j, builddir)
            ln = _libname(art)
            if not ln:
                raise CMakeError('%s: library name %s' % (name, art))
            key, t = 'lib' + ln[0], Target('lib', ln[0])
            if ln[1] == 'so':
                t.shared = True
                set_version(t, ln[2], '%s (%s; VERSION/SOVERSION)'
                            % (name, art))
            else:
                t.static = True
        add_sources(t, srcs, lf)
        t.kept = sorted(kept)
        t.built = sorted(built)
        t.libs, t.libkinds, t.syslibs, t.ldflags = link_of(j)
        t.linklang = j.get('link', {}).get('language', '')
        t.upstream_targets = [name]
        link_only(t)
        if key in out:
            out[key] = _merge(out[key], t)
        else:
            out[key] = t
    return out


def _nopic(lf, shared_target):
    """LF without what CMake adds to a shared library's compile only:
    -fPIC (BSD make compiles the shared objects PIC itself) and
    -D<target>_EXPORTS, its default DEFINE_SYMBOL, a Windows dllexport
    hook."""
    drop = set(PIC) | {'-D%s_EXPORTS' % re.sub(r'[^A-Za-z0-9_]', '_',
                                                  shared_target)}
    return {k: [f for f in v if f not in drop] for k, v in lf.items()}


def _merge(a, b):
    """One lib target from a static and a shared CMake target: the same
    sources and flags, but for what _nopic() drops, in the shared
    library's order."""
    st, sh = (b, a) if a.shared else (a, b)
    # Archive member order means nothing (the linker pulls members by
    # symbol); the shared library's link order is kept.
    if sorted((s.path, s.group, s.flags) for s in a.sources) != \
            sorted((s.path, s.group, s.flags) for s in b.sources) \
            or _nopic(sh.langflags, sh.upstream_targets[0]) != \
            _nopic(st.langflags, sh.upstream_targets[0]):
        raise CMakeError('lib%s: static and shared builds differ (%s, %s)'
                         % (a.name, a.upstream_targets[0], b.upstream_targets[0]))
    s, t = sh, st
    s.langflags = st.langflags
    s.static = True
    s.kept = sorted(set(s.kept) | set(t.kept))
    s.built = sorted(set(s.built) | set(t.built))
    s.upstream_targets += t.upstream_targets
    return s
