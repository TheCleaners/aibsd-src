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

from .desc import Rule, Source, Target

QUERIES = ('codemodel-v2', 'toolchains-v1', 'cache-v2', 'cmakeFiles-v1')

# Flags that only decorate output.  -fPIC stays: a static-only
# library may want it (compiler-rt's builtins end up in shared
# objects); _merge drops it from a shared build BSD make makes PIC.
DROP = {'-fdiagnostics-color', '-fcolor-diagnostics'}
PIC = ('-fPIC', '-fpic')
DROP_PAIRS = {('-Xclang', '-fno-pch-timestamp')}

LANGS = ('C', 'CXX', 'ASM')


class CMakeError(Exception):
    pass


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


def _ninja(builddir, *args):
    r = subprocess.run(['ninja', '-C', builddir] + list(args),
                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                       text=True)
    return r.stdout if r.returncode == 0 else ''


def _mark(p, builddir, srcroot):
    """An absolute path as @S/ or @B/, else unchanged."""
    if p.startswith(builddir + '/'):
        return '@B/' + os.path.relpath(p, builddir)
    if p.startswith(srcroot + '/'):
        return '@S/' + os.path.relpath(p, srcroot)
    return p


def _rule(builddir, srcroot, rel, tools):
    """The Rule that makes REL (build-tree relative), its tool a
    program of the build: TOOLS maps program paths to target names."""
    cmd = _ninja(builddir, '-t', 'commands', '-s', rel).strip()
    if not cmd or '\n' in cmd:
        raise CMakeError('%s: no single command makes it' % rel)
    parts = [shlex.split(c) for c in cmd.split(' && ')]
    cwd, depfile, run, ninjadep = builddir, None, None, None
    for p in parts:
        if p[:1] == ['cd'] and len(p) == 2:
            cwd = p[1]
        elif len(p) > 2 and p[1:3] == ['-E', 'cmake_transform_depfile']:
            depfile, ninjadep = p[-2], p[-1]
        elif run is None:
            run = p
        else:
            raise CMakeError('%s: command does more than one thing: %s'
                             % (rel, cmd))
    tool = tools.get(os.path.normpath(os.path.join(cwd, run[0])))
    if tool is None:
        raise CMakeError('%s: made by %s, not a program of the build'
                         % (rel, run[0]))
    args = _rule_args(run[1:], cwd, depfile, builddir, srcroot, rel)
    # Inputs: ninja's explicit ones, and what the command said it read
    # (the deps log, or the depfile CMake rewrote for ninja).
    ins = []
    for line in _ninja(builddir, '-t', 'deps', rel).splitlines()[1:]:
        if line.strip():
            ins.append(os.path.normpath(os.path.join(builddir,
                                                     line.strip())))
    if ninjadep and os.path.exists(ninjadep):
        with open(ninjadep) as f:
            words = f.read().replace('\\\n', ' ').split()
        for w in words[1:]:
            if not w.endswith(':'):
                ins.append(os.path.normpath(os.path.join(builddir, w)))
    q = _ninja(builddir, '-t', 'query', rel).splitlines()
    sect = None
    for line in q:
        st = line.strip()
        if st.startswith('input:'):
            sect = 'in'
        elif st == 'outputs:':
            sect = None
        elif sect == 'in' and st and not st.startswith('|'):
            ins.append(os.path.normpath(os.path.join(builddir, st)))
    toolpath = os.path.normpath(os.path.join(cwd, run[0]))
    inputs = list(dict.fromkeys(_mark(i, builddir, srcroot) for i in ins
                                if i != toolpath))
    for i in inputs:
        if not i.startswith(('@S/', '@B/')):
            raise CMakeError('%s: reads %s, outside the trees' % (rel, i))
    return Rule([rel], tool, os.path.relpath(cwd, builddir), args, inputs)


# Options a path follows, joined or as the next argument.
_PATHOPTS = ('-I', '-isystem', '-iquote', '-idirafter', '-include')


def _rule_args(argv, cwd, depfile, builddir, srcroot, rel):
    """ARGV with the depfile argument dropped (ninja's business, not
    make's) and paths marked @S/ or @B/; a path that stays absolute,
    or names the trees in another form, is refused."""
    deps = set()
    if depfile:
        d = os.path.normpath(os.path.join(cwd, depfile))
        deps = {d, os.path.relpath(d, cwd), depfile}
    args, i = [], 0
    while i < len(argv):
        a = argv[i]
        nxt = argv[i + 1] if i + 1 < len(argv) else None
        # The depfile: alone, after its option, or joined to it.
        if a in deps:
            if args and args[-1].startswith('-'):
                args.pop()
            i += 1
            continue
        if a.startswith('-') and nxt in deps:
            i += 2
            continue
        if any(a.endswith(x) and re.fullmatch(r'--?[A-Za-z-]*=?',
                                              a[:-len(x)]) for x in deps):
            i += 1
            continue
        if a in _PATHOPTS and nxt is not None:
            p = os.path.normpath(os.path.join(cwd, nxt))
            m = _mark(p, builddir, srcroot)
            if m.startswith('@B/') and os.path.isdir(p):
                raise CMakeError('%s: %s %s: a build-tree directory as a '
                                 'separate argument' % (rel, a, nxt))
            args += [a, m if (os.path.isabs(nxt) or m != p) else nxt]
            i += 2
            continue
        for opt in _PATHOPTS + ('',):
            v = a[len(opt):]
            if opt and v.startswith('='):
                opt, v = opt + '=', v[1:]
            if a.startswith(opt) and os.path.isabs(v):
                a = opt + _mark(v, builddir, srcroot)
                break
        else:
            if '=' in a and a.startswith('-'):
                k, v = a.split('=', 1)
                if os.path.isabs(v):
                    a = k + '=' + _mark(v, builddir, srcroot)
        # A relative path to a file the configure step or another
        # command left in the build tree: kept or made by this import.
        if not a.startswith(('-', '@')):
            f = os.path.normpath(os.path.join(cwd, a))
            r = os.path.relpath(f, builddir)
            if os.path.isfile(f) and f.startswith(builddir + '/') \
                    and r != rel:
                a = '@B/' + r
        if '/' in a and (builddir in a or srcroot in a or
                         re.search(r'(^|[=,])/', a)):
            raise CMakeError('%s: argument %s names a path outside the '
                             'trees' % (rel, a))
        args.append(a)
        i += 1
    return args


_PREFIXMAP = ('-fdebug-prefix-map=', '-ffile-prefix-map=',
              '-fmacro-prefix-map=', '-fprofile-prefix-map=')


def _clean(tokens, builddir):
    """TOKENS without flags of the configuring machine: colour, PCH
    timestamps, and path maps from the build tree (copied headers a
    BSD make build reads from the source tree)."""
    out, i = [], 0
    while i < len(tokens):
        t = tokens[i]
        if t.startswith(_PREFIXMAP) and \
                t.split('=', 1)[1].startswith(builddir + '/'):
            i += 1
            continue
        if i + 1 < len(tokens) and (t, tokens[i + 1]) in DROP_PAIRS:
            i += 2
            continue
        if t not in DROP:
            out.append(t)
        i += 1
    return out


class _Copies:
    """What made each file in the build tree, from ninja's graph, and
    which build-tree files each target's objects read (its deps log)."""

    def __init__(self, builddir, srcroot, warn):
        self.warn = warn
        self.unknown = set()
        self.builddir = builddir
        self.srcroot = srcroot
        self.cache = {}
        self.reads = None              # {target: {build-tree file}}
        r = subprocess.run(['ninja', '-C', builddir, '-t', 'deps'],
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                           text=True)
        cur = None
        for line in r.stdout.splitlines():
            if line and not line[0].isspace():
                m = re.search(r'CMakeFiles/([^/]+)\.dir/', line)
                cur = m[1] if m else None
                if cur is not None:
                    if self.reads is None:
                        self.reads = {}
                    self.reads.setdefault(cur, set())   # perhaps none
            elif cur is not None and line.strip():
                f = os.path.normpath(os.path.join(builddir, line.strip()))
                if f.startswith(builddir + '/'):
                    self.reads.setdefault(cur, set()).add(
                        os.path.relpath(f, builddir))

    def used(self, target, rel):
        """Whether TARGET's objects read REL (unknown: yes)."""
        if self.reads is None:
            return True
        if target not in self.reads:
            if target not in self.unknown:
                self.unknown.add(target)
                self.warn('%s: no compile of it in the deps log (built '
                          'only in part?); keeping every configured file '
                          'of its include directories' % target)
            return True
        return rel in self.reads[target]

    def origin(self, path):
        """('copy', srcpath) | ('configured', None) | ('built', None)."""
        if path in self.cache:
            return self.cache[path]
        rel = os.path.relpath(path, self.builddir)
        r = subprocess.run(['ninja', '-C', self.builddir, '-t', 'query', rel],
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                           text=True)
        inputs, sect = [], None
        for line in r.stdout.splitlines():
            s = line.strip()
            if s.startswith('input:'):
                sect = 'in'
            elif s == 'outputs:':
                sect = 'out'
            elif sect == 'in' and s and not s.startswith('|'):
                inputs.append(s)
        if r.returncode or not inputs:
            res = ('configured', None)
        else:
            src = [i for i in inputs if os.path.isabs(i)
                   and i.startswith(self.srcroot + '/')]
            res = ('built', None)
            if len(src) == 1 and os.path.isfile(path) and \
                    _same(path, src[0]):
                res = ('copy', src[0])
        self.cache[path] = res
        return res


def _same(a, b):
    with open(a, 'rb') as f, open(b, 'rb') as g:
        return f.read() == g.read()


# CMake's bookkeeping in a build-tree directory, never read by a compile.
_BOOKKEEPING = re.compile(r'(^|/)(CMakeFiles/|cmake_install\.cmake$)|\.d$')


def _includes(paths, copies, kept, built, target, warn):
    """Include directories, build-tree ones replaced: -I@K/<dir> for its
    configured files, then the source directories its copies come
    from."""
    out = []
    b, s = copies.builddir, copies.srcroot
    for p, system in paths:
        opt = '-isystem' if system else '-I'
        if p.startswith(s + '/') or p == s:
            out.append(opt + os.path.relpath(p, s))
            continue
        if not p.startswith(b + '/'):
            warn('include directory %s is outside the source and build '
                 'trees; dropped' % p)
            continue
        rel = os.path.relpath(p, b)
        roots, conf, made = [], False, False
        for root, _, files in os.walk(p):
            for fn in sorted(files):
                f = os.path.join(root, fn)
                kind, src = copies.origin(f)
                inner = os.path.relpath(f, p)
                if kind == 'copy':
                    if not src.endswith('/' + inner):
                        raise CMakeError('%s: copied from %s under another '
                                         'name' % (f, src))
                    r = os.path.relpath(src[:-len(inner) - 1], s)
                    if r not in roots:
                        roots.append(r)
                else:
                    r = os.path.relpath(f, b)
                    if _BOOKKEEPING.search(r) or not copies.used(target, r):
                        continue
                    if kind == 'built':
                        built.add(r)
                        made = True
                    else:
                        kept.add(r)
                        conf = True
        if made:
            out.append(opt + '@O/' + rel)
        if conf:
            out.append(opt + '@K/' + rel)
        out += [opt + r for r in roots]
    return out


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


def _libname(on_disk):
    """'libc++.so.1.0' -> ('c++', '1', '0'); 'libunwind.a' -> ...."""
    m = re.fullmatch(r'lib(.+?)\.(a|so)((?:\.\d+)*)', os.path.basename(on_disk))
    if not m:
        return None
    ver = m[3].lstrip('.').split('.') if m[3] else []
    return m[1], m[2], ver


def _link_order(srcs, j, builddir, srcroot):
    """SRCS in the order the link takes their objects (ninja's edge for
    the target's file), which decides the order of static constructors
    and which copy of a COMDAT group is kept.  The file API lists a
    target's own sources before its object libraries'."""
    if not srcs:
        return srcs
    objs = []
    art = _artifact(j, builddir)
    for line in _ninja(builddir, '-t', 'query', art).splitlines()[2:]:
        st = line.strip()
        if st == 'outputs:' or st.startswith('|'):
            break
        if st.endswith('.o'):
            objs.append(st)
    if not objs:
        raise CMakeError('%s: no objects in the link of %s'
                         % (j['name'], art))

    def place(item):
        src = item[0]
        tag = '/CMakeFiles/%s.dir/' % src.owner
        best, at = 0, None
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


def _extra(base, fl):
    """FL's flags beyond BASE, if FL is BASE with flags added."""
    i, extra = 0, []
    for f in fl:
        if i < len(base) and f == base[i]:
            i += 1
        else:
            extra.append(f)
    return extra if i == len(base) else None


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


def _check_paths(ts, *roots):
    """Generated Makefiles are committed: no flag may hold the paths
    of the machine that configured the build."""
    for t in ts.values():
        flags = [f for v in t.langflags.values() for f in v]
        flags += [f for s in t.sources for f in s.flags] + t.ldflags
        flags += [a for r in t.rules for a in r.args]
        for f in flags:
            for r in roots:
                if r in f:
                    raise CMakeError('lib%s: flag %s holds the path %s'
                                     % (t.name, f, r) if t.kind == 'lib'
                                     else '%s: flag %s holds the path %s'
                                     % (t.name, f, r))


def _targets(raw, want, builddir, srcroot, copies, warn, link_of,
             sources_of, done):
    out = {}
    for name, j in raw.items():
        if any(name in t.cmake_targets for t in done.values()):
            continue
        if name not in want or j['type'] not in (
                'STATIC_LIBRARY', 'SHARED_LIBRARY', 'EXECUTABLE'):
            continue
        kept, built = set(), set()
        srcs = _link_order(sources_of(j, kept, built), j, builddir, srcroot)
        # Per language, the flags most sources share.
        lf, count = {}, {}
        for src, lang, fl in srcs:
            k = (lang, tuple(fl))
            count[k] = count.get(k, 0) + 1
        for (lang, fl), c in sorted(count.items(), key=lambda x: -x[1]):
            lf.setdefault(lang, list(fl))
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
                if not ln[2]:
                    raise CMakeError('%s: shared library %s has no version '
                                     '(VERSION/SOVERSION)' % (name, art))
                t.shlib_major = ln[2][0]
                t.shlib_minor = ln[2][1] if len(ln[2]) > 1 else ''
                t.shlib_teeny = ln[2][2] if len(ln[2]) > 2 else ''
                if len(ln[2]) > 3:
                    raise CMakeError('%s: version %s has more than three '
                                     'parts' % (name, art))
            else:
                t.static = True
        for src, lang, fl in srcs:
            src.lang = src.group = lang
            extra = _extra(lf[lang], fl)
            if extra is None:
                other = [k for k, v in lf.items() if v == fl]
                if other:
                    src.group = other[0]
                else:
                    src.group = '%s_%d' % (lang, 1 + sum(
                        1 for k in lf if k.split('_')[0] == lang))
                    lf[src.group] = fl
                extra = []
            src.flags = extra
            t.sources.append(src)
        t.langflags = lf
        t.kept = sorted(kept)
        t.built = sorted(built)
        t.libs, t.libkinds, t.syslibs, t.ldflags = link_of(j)
        t.linklang = j.get('link', {}).get('language', '')
        t.cmake_targets = [name]
        # Link flags that are only the compile flags again, unless the
        # driver needs them to link too: BSD make's link line does not
        # carry COPTS.
        comp = {f for fl in lf.values() for f in fl}
        t.ldflags = [f for f in t.ldflags
                     if f not in comp or f.startswith(_LINKTOO)]
        if key in out:
            out[key] = _merge(out[key], t)
        else:
            out[key] = t
    return out


_LINKTOO = ('-pthread', '-flto', '-fno-lto', '-fsanitize', '-fno-sanitize',
            '-fprofile', '-fcoverage', '-fopenmp', '-fxray', '-m32', '-m64',
            '-mx32', '-mabi=', '--target=', '-static', '-nostdlib', '-nodefaultlibs', '-stdlib',
            '-rtlib', '--rtlib', '-unwindlib', '--unwindlib', '--sysroot',
            '-fuse-ld', '-shared-libgcc', '-static-libgcc')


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
            or _nopic(sh.langflags, sh.cmake_targets[0]) != \
            _nopic(st.langflags, sh.cmake_targets[0]):
        raise CMakeError('lib%s: static and shared builds differ (%s, %s)'
                         % (a.name, a.cmake_targets[0], b.cmake_targets[0]))
    s, t = sh, st
    s.langflags = st.langflags
    s.static = True
    s.kept = sorted(set(s.kept) | set(t.kept))
    s.built = sorted(set(s.built) | set(t.built))
    s.cmake_targets += t.cmake_targets
    return s
