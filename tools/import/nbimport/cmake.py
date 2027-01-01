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

from . import cmakeinstall
from .desc import Source, Target
from .ninjagraph import (DROP, PIC, ReadError, _BOOKKEEPING, _Copies,  # noqa
                         _check_paths, _clean, _extra, _includes, _libname,
                         _mark, _ninja, _rule, _rule_args, add_sources, rules_of,
                         common_flags, is_made, link_objects, link_only, resolve,
                         set_version)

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
    """A CMake fragment's arguments.  Fragments are written for the
    Ninja generator: $ is doubled for ninja, and the rest is quoted for
    the shell, where \\$ in double quotes is $ (shlex keeps the
    backslash)."""
    return [t.replace('\\$', '$')
            for t in shlex.split(fragment.replace('$$', '$'))]


def _joined(toks):
    """TOKS with a -D or -U that stands alone (-D NAME, as libomp writes
    its definitions) joined to its argument."""
    out = []
    for t in toks:
        if out and out[-1] in ('-D', '-U'):
            out[-1] += t
        else:
            out.append(t)
    return out


def _rpath(t, builddir, root=None):
    """-Wl,-rpath,LIST without LIST's build-tree entries (CMake's build
    run path) and empty ones (which would search the current
    directory), a sysroot ROOT's made the installed system's, or None
    if nothing else is left."""
    head, _, paths = t.partition('-rpath,')
    keep = [p[len(root):] if root and p.startswith(root + '/') else p
            for p in paths.split(':') if p and not p.startswith(builddir)]
    keep = list(dict.fromkeys(keep))
    return head + '-rpath,' + ':'.join(keep) if keep else None


def _sysroot_flag(t, root):
    """A flag naming a directory of the cross build's sysroot, made the
    destdir's (-I, -L) or the installed system's (-rpath); what a -L
    finds there is found there at run time too."""
    for opt in ('-I', '-isystem', '-L', '-Wl,-rpath-link,', '-Wl,-rpath,'):
        if root and t.startswith(opt + root + '/'):
            d = os.path.normpath(t[len(opt) + len(root) + 1:])
            if opt == '-Wl,-rpath,':
                return [opt + '/' + d]
            return [opt + '@D/' + d] + (
                ['-Wl,-rpath,/' + d] if opt == '-L' else [])
    return [t]


def _group_flags(g, copies, kept, built, target, warn):
    toks = []
    for f in g.get('compileCommandFragments', []):
        toks += _joined(_tokens(f['fragment']))
    root = g.get('sysroot', {}).get('path')
    toks = [f for t in _clean(toks, copies.builddir)
            for f in _sysroot_flag(t, root)]
    defs = ['-D' + d['define'] for d in g.get('defines', [])]
    incs = _includes([(i['path'], i.get('isSystem', False))
                      for i in g.get('includes', [])],
                     copies, kept, built, target, warn, sysroot=root)
    return defs + incs + toks       # the order of CMake's Ninja rules


def _artifact(j, builddir):
    """The file a library or program builds.  For a versioned shared
    library the file API gives only the link name (libc++.so), for a
    versioned program the symlink (bin/clang to bin/clang-23); ninja's
    graph has the symlink edge from the real file."""
    arts = [a['path'] for a in j.get('artifacts', [])]
    name = arts[0] if arts else j.get('nameOnDisk', '')
    if j['type'] not in ('SHARED_LIBRARY', 'EXECUTABLE') or not name:
        return name
    for _ in range(3):
        r = subprocess.run(['ninja', '-C', builddir, '-t', 'query', name],
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                           text=True)
        lines = r.stdout.splitlines()
        if len(lines) < 3 or not re.search(
                r'CMAKE_SYMLINK_(LIBRARY|EXECUTABLE)', lines[1]):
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


def read(builddir, srcroot, warn=None, targets=None, native=None,
         install=None, made=(), leave=()):
    """{target name: Target} for the libraries and programs of the
    configured build tree BUILDDIR, whose sources are under SRCROOT;
    with TARGETS, only those CMake targets and what they link with.
    NATIVE, (directory, [names]): programs in that directory, which a
    cross build's rules run on the building host (LLVM_NATIVE_TOOL_DIR);
    rules name them as tools, but they are not targets of the build.
    INSTALL, the prefix upstream installs under: the libraries and
    programs upstream installs (and what they link), each with where
    and how it is installed, and a 'files' target install-<component>
    per component of everything else it installs (cmakeinstall: read
    after an install, from its manifest).
    MADE, name patterns: build-tree files that hand-written rules make
    (import.conf); an object among them is theirs to link too.  LEAVE, name patterns:
    installed files the import leaves out."""
    import sys
    warn = warn or (lambda m: print('cmake: %s' % m, file=sys.stderr))
    builddir = os.path.realpath(builddir)
    srcroot = os.path.realpath(srcroot)
    rep = Reply(builddir)
    cm = rep.object('codemodel')
    # Relative source paths are relative to the configured project's
    # top, which may be below SRCROOT (compiler-rt/lib/builtins).
    projtop = resolve(os.path.realpath(cm['paths']['source']), builddir)
    cfg = cm['configurations'][0]
    raw = {t['name']: rep.load(t['jsonFile']) for t in cfg['targets']}
    byid = {j['id']: n for n, j in raw.items()}
    tools = {}
    for n, j in raw.items():
        if j['type'] == 'EXECUTABLE':
            for a in j.get('artifacts', []):
                tools[os.path.normpath(os.path.join(builddir,
                                                    a['path']))] = n
    native_names = set()
    if native:
        ndir, names = native
        for n in names:
            # Not resolved: CMake runs them by the link's own path.
            tools[os.path.normpath(os.path.join(os.path.abspath(ndir),
                                                n))] = n
            tools[os.path.normpath(os.path.join(builddir, '.native',
                                                n))] = n
        native_names = set(names)
    inst = None
    if install:
        plan = cmakeinstall.plan(builddir, install, leave)
        inst = cmakeinstall.installed(plan, raw, builddir)
        targets = sorted(set(targets or ()) | set(inst))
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
    copies.made = made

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
            p = resolve(p, builddir)
            gi = s.get('compileGroupIndex')
            if gi is not None:
                if '/cmake_pch' in p:
                    raise CMakeError('%s: precompiled headers; configure '
                                     'with -DCMAKE_DISABLE_PRECOMPILE_'
                                     'HEADERS=ON' % j['name'])
                copied = False
                if p.startswith(srcroot + '/'):
                    rel = os.path.relpath(p, srcroot)
                elif p.startswith(builddir + '/') and not _ninja(
                        builddir, '-t', 'query',
                        os.path.relpath(p, builddir)):
                    # Configured (clang's clang-driver.cpp, from
                    # llvm-driver-template.cpp.in): no build rule makes
                    # it, so it is kept with the import.
                    kept.add(os.path.relpath(p, builddir))
                    rel = '@K/' + os.path.relpath(p, builddir)
                elif is_made(os.path.relpath(p, builddir), made):
                    built.add(os.path.relpath(p, builddir))
                    rel = '@O/' + os.path.relpath(p, builddir)
                elif copies.origin(p)[0] == 'copy':
                    # A source under other names, compiled once for
                    # each (compiler-rt's outline atomics, lse.S).
                    rel = os.path.relpath(copies.origin(p)[1], srcroot)
                    copied = True
                else:
                    raise CMakeError('%s: source %s is neither in the '
                                     'source tree nor configured'
                                     % (j['name'], p))
                src = Source(rel, os.path.basename(p))
                src.owner = j['name']
                # Not part of the description: how the link names it.
                # (a build-tree source's from its build directory).
                base = os.path.join(builddir, j['paths']['build']) \
                    if copied or rel.startswith(('@K/', '@O/')) else \
                    os.path.join(projtop, j['paths']['source'])
                src.objpath = '/'.join(
                    '__' if c == '..' else c for c in os.path.relpath(
                        p, base).split('/'))
                out.append((src, groups[gi]['language'], gflags[gi]))
            elif p.endswith('.o') and s.get('isGenerated') and \
                    is_made(os.path.relpath(p, builddir), made):
                continue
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
        libs, kinds, syslibs, ldflags, whole = [], {}, [], [], []
        inwhole = False
        root = j.get('link', {}).get('sysroot', {}).get('path')
        prefix = '-Wl,-rpath,%s/' % (install or '\n')
        for f in j.get('link', {}).get('commandFragments', []):
            role = f.get('role')
            for t in [x for y in _tokens(f['fragment'])
                      for x in _sysroot_flag(y, root)]:
                # Archives linked whole: kept with their libraries, as
                # the emitter cannot keep a flag between two of them.
                if t == '-Wl,--whole-archive':
                    inwhole = True
                    continue
                if t == '-Wl,--no-whole-archive':
                    inwhole = False
                    continue
                if role == 'libraries':
                    m = _libname(t) if not t.startswith('-') else None
                    if m:
                        libs.append(m[0])
                        if inwhole and m[0] not in whole:
                            whole.append(m[0])
                        if kinds.setdefault(m[0], m[1]) != m[1]:
                            raise CMakeError('%s: links lib%s both static '
                                             'and shared' % (j['name'], m[0]))
                    elif t.startswith('-l'):
                        syslibs.append(t[2:])
                    elif t.startswith('-Wl,-rpath-link,') and builddir in t:
                        continue                    # the build tree
                    elif t.startswith('-Wl,-rpath,'):
                        t = _rpath(t, builddir, root)     # the build tree's
                        if t:
                            ldflags.append(t)
                    else:
                        # LLVM lists libLLVM's version script with the
                        # libraries, not the flags.
                        if builddir in t or srcroot in t:
                            m = _tree_flag(t, builddir, srcroot)
                            if not m:
                                raise CMakeError('%s: link item %s names '
                                                 'the trees' % (j['name'], t))
                            t = m
                        ldflags.append(t)
                elif role == 'flags':
                    if t in ('-shared', '-fuse-ld=lld', '-fdiagnostics-color',
                             '-Wl,--color-diagnostics'):
                        continue
                    if t.startswith('-Wl,-rpath-link,') and builddir in t:
                        continue
                    if t.startswith('-Wl,-rpath,'):
                        t = _rpath(t, builddir, root)
                        if not t:
                            continue
                    if builddir in t or srcroot in t:
                        m = _tree_flag(t, builddir, srcroot)
                        if not m:
                            raise CMakeError('%s: link flag %s names the '
                                             'trees' % (j['name'], t))
                        t = m
                    ldflags.append(t)
        # Repeats are kept (archives that need each other are listed
        # again), but not one right after another.
        def squeeze(xs):
            return [x for i, x in enumerate(xs) if i == 0 or xs[i - 1] != x]
        ldflags = ['-Wl,-rpath,@P/' + t[len(prefix):]
                   if t.startswith(prefix) else t for t in ldflags]
        return (squeeze(libs), kinds, squeeze(syslibs),
                list(dict.fromkeys(ldflags)), whole)

    rules = {}

    def add_rules(t):
        return rules_of(t, builddir, srcroot, tools, rules, made)

    out = {}
    while True:
        for k, t in _targets(raw, want, builddir, srcroot, copies, warn,
                             link_of, sources_of, done=out,
                             named=set(targets or ())).items():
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
        more -= native_names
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
    if inst is not None:
        _install(out, inst, raw, plan, builddir, srcroot, copies, add_rules,
                 native_names)
    sysroots = {s['path'] for j in raw.values() for s in [
        g.get('sysroot') for g in j.get('compileGroups', [])] if s}
    # The rules' tools (TableGen) may be told the sysroot's headers too:
    # the destdir's.
    root = next(iter(sysroots), None)
    for t in out.values():
        for r in t.rules:
            r.args = [f for a in r.args for f in _sysroot_flag(a, root)]
    _check_paths(out, builddir, srcroot, projtop, *sysroots)
    return out


def _install(out, inst, raw, plan, builddir, srcroot, copies, add_rules,
             native_names):
    """Mark the targets of OUT with where upstream installs them (INST,
    cmakeinstall.installed()), and add a files target per component of
    what else it installs."""
    for t in out.values():
        if t.kind not in ('lib', 'prog'):
            continue
        mine = [n for n in t.upstream_targets if n in inst]
        if not mine:
            if t.kind == 'prog':
                raise CMakeError('%s: built, but upstream does not install '
                                 'it' % t.name)
            t.private = True
            continue
        e = inst[mine[0]]
        t.installdir = e['dir']
        t.installname = e['name']
        t.installnames = list(e['names'])
        t.links = sorted(e['links'])
    dirs = cmakeinstall.component_dirs(builddir)
    for comp, fs in sorted(cmakeinstall.files(plan, builddir, srcroot,
                                              copies).items()):
        key = 'install-' + comp
        if key in out:
            raise CMakeError('%s: a target of that name' % key)
        t = Target('files', key)
        t.upstream_targets = []
        t.upstream_dirs = dirs.get(comp, [])
        for path, origin, prog in fs:
            t.files.append((path, origin))
            if prog:
                t.programs.append(path)
            if origin.startswith('@K/'):
                t.kept.append(origin[3:])
            elif origin.startswith('@B/'):
                t.built.append(origin[3:])
        t.kept = sorted(set(t.kept))
        t.built = sorted(set(t.built))
        if t.built:
            more = add_rules(t) - set(native_names)
            if more:
                raise CMakeError('%s: its rules run %s, which are not '
                                 'native tools' % (key, ' '.join(sorted(more))))
        out[key] = t


def _tree_flag(f, builddir, srcroot):
    """Link flag F with a path in a tree (-Wl,--version-script,PATH)
    as @K/ (the build tree: kept) or @S/ (the sources), or None."""
    for root, tag in sorted(((builddir, '@K/'), (srcroot, '@S/')),
                            key=lambda x: -len(x[0])):
        i = f.find(root + '/')
        if i >= 0 and f[i - 1:i] in (',', '='):
            rest = f[i + len(root) + 1:]
            if builddir in rest or srcroot in rest:
                return None
            # LLVM writes ${CMAKE_CURRENT_BINARY_DIR}/./lib/...
            return f[:i] + tag + os.path.normpath(rest)
    return None


def _targets(raw, want, builddir, srcroot, copies, warn, link_of,
             sources_of, done, named=()):
    """The libraries and programs of WANT; and the targets that only
    put files in the build tree, when NAMED (asked for by name)."""
    out = {}
    for name, j in raw.items():
        if any(name in t.upstream_targets for t in done.values()):
            continue
        if name in named and j['type'] in ('UTILITY', 'INTERFACE_LIBRARY'):
            t = _files_target(name, j, builddir, srcroot)
            if t:
                out[name] = t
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
                t.ldscript = _ldscript(builddir, art, ln[0])
                if ln[2]:
                    set_version(t, ln[2], '%s (%s; VERSION/SOVERSION)'
                                % (name, art))
                else:
                    # Upstream gives it no version (compiler-rt's
                    # runtimes, which clang links by path): NetBSD's
                    # starts at 0.0, as its older build had them.
                    set_version(t, ['0', '0'], name)
                    t.unversioned = True
            else:
                t.static = True
        add_sources(t, srcs, lf)
        t.kept = sorted(kept)
        t.built = sorted(built)
        t.libs, t.libkinds, t.syslibs, t.ldflags, t.whole = link_of(j)
        # A build-tree file a link flag names (a version script a
        # Python script made from the archive): kept as made at import.
        t.kept = sorted(set(t.kept) | {f.split('@K/', 1)[1]
                                       for f in t.ldflags if '@K/' in f})
        t.linklang = j.get('link', {}).get('language', '')
        t.upstream_targets = [name]
        t.upstream_dirs = [os.path.normpath(j['paths']['build'])]
        link_only(t)
        if key in out:
            try:
                out[key] = _merge(out[key], t)
            except CMakeError:
                # compiler-rt builds a runtime's archive and its shared
                # library from different sources (asan: the dynamic one
                # with ASAN_DYNAMIC=1): two Makefiles, the shared one in
                # lib<name>-shared.  Only for those unversioned runtimes,
                # which clang links by path; other libraries must agree.
                sh = t if t.shared else out[key]
                if not sh.unversioned or out[key].shared == t.shared:
                    raise
                sh.dirsuffix = '-shared'
                out[key + '-shared'] = sh
                out[key] = out[key] if sh is t else t
        else:
            out[key] = t
    return out


_COPY = re.compile(r'cmake$')

_COMPONENT = re.compile(r'^if\(CMAKE_INSTALL_COMPONENT STREQUAL "([^"]+)"')
_INSTALL = re.compile(r'^\s*file\(INSTALL DESTINATION "\$\{CMAKE_INSTALL_PREFIX\}'
                      r'/([^"]*)" TYPE FILE (.*)\)\s*$')


def install_files(builddir):
    """What upstream's install scripts (cmake_install.cmake) install as
    plain files, per component: {component: {destination path under
    the prefix: the installed file}}."""
    out = {}
    for d, _, names in os.walk(builddir):
        if 'cmake_install.cmake' not in names or '/CMakeFiles' in d:
            continue
        comp = None
        with open(os.path.join(d, 'cmake_install.cmake')) as f:
            lines = iter(f)
            for line in lines:
                # A long FILES list goes on, one file a line, to the
                # closing parenthesis.
                if (line.lstrip().startswith('file(INSTALL ')
                        and not line.rstrip().endswith(')')):
                    for more in lines:
                        if more.strip() == ')':
                            line = line.rstrip() + ' )\n'
                            break
                        line = line.rstrip() + ' ' + more.strip()
                m = _COMPONENT.match(line)
                if m:
                    comp = m.group(1)
                    continue
                if line.startswith('endif()'):
                    comp = None
                    continue
                m = _INSTALL.match(line)
                if not m or comp is None:
                    continue
                rest = m.group(2)
                if 'RENAME' in rest.split():
                    continue
                files = re.split(r'(?:^|\s)FILES\s', rest, maxsplit=1)
                files = shlex.split(files[1]) if len(files) == 2 else []
                for src in files:
                    dest = os.path.join(m.group(1), os.path.basename(src))
                    out.setdefault(comp, {})[dest] = src
    return out


def _files_target(name, j, builddir, srcroot):
    """A target that only puts files in the build tree for installing
    (clang-resource-headers: copies of source headers and tblgen
    output), as a 'files' Target; None if it has no such files."""
    t = Target('files', name)
    t.upstream_targets = [name]
    seen = set()
    for s in j.get('sources', []):
        p = s['path']
        if not os.path.isabs(p):
            p = os.path.join(srcroot, p)
        # A custom command's output may be listed only by its .rule
        # (libc++'s headers).
        from_rule = p.endswith('.rule')
        if from_rule:
            p = p[:-len('.rule')]
            if p.endswith('CMakeFiles/' + name):
                continue
        if not p.startswith(builddir + '/') or p in seen:
            continue
        seen.add(p)
        dest = os.path.relpath(p, builddir)
        cmd = _ninja(builddir, '-t', 'commands', '-s', dest).strip()
        if not cmd and dest.endswith('CMakeFiles/' + name):
            continue                # the target's own stamp
        run = None
        for c in cmd.split(' && '):
            w = shlex.split(c)
            if w[:1] != ['cd']:
                run = w
        if not run or len(run) != 5 or not _COPY.search(run[0]) or \
                run[1:3] not in (['-E', 'copy_if_different'],
                                 ['-E', 'copy']):
            # Made by a program from sources only (libc++'s IWYU
            # mapping, by a Python script): kept as made at import,
            # since the build runs no import-time generator.
            if os.path.exists(p) and _from_sources_only(builddir, dest,
                                                        srcroot):
                t.kept.append(dest)
                t.files.append((dest, '@K/' + dest))
                continue
            py = [shlex.split(c) for c in cmd.split(' && ')]
            py = [w for w in py if w and 'python' in os.path.basename(w[0])]
            if from_rule and py:
                # A stamp whose Python command writes the real file
                # (compiler-rt's .syms, from the built archive): kept
                # as made at import, as a version script is.
                outs = [os.path.normpath(os.path.join(builddir, w))
                        for c in py for a, w in zip(c, c[1:]) if a == '-o']
                outs = [o for o in outs if o.startswith(builddir + '/')
                        and os.path.isfile(o)]
                for o in outs:
                    r = os.path.relpath(o, builddir)
                    if r not in t.kept:
                        t.kept.append(r)
                        t.files.append((r, '@K/' + r))
                if outs:
                    continue
            if from_rule:
                # An intermediate one of the target's copies is made
                # from; read through the copy's built input.
                continue
            raise CMakeError('%s: %s is made by %s, not a copy'
                             % (name, dest, cmd))
        src = resolve(os.path.normpath(run[3]), builddir)
        if src.startswith(srcroot + '/'):
            t.files.append((dest, '@S/' + os.path.relpath(src, srcroot)))
        elif src.startswith(builddir + '/'):
            b = os.path.relpath(src, builddir)
            t.files.append((dest, '@B/' + b))
            t.built.append(b)
        else:
            raise CMakeError('%s: %s is a copy of %s, outside the trees'
                             % (name, dest, src))
    _installed_with(t, builddir, srcroot)
    t.files.sort()
    t.built = sorted(set(t.built))
    return t if t.files else None


def _installed_with(t, builddir, srcroot):
    """Add to files target T what upstream installs with its files but
    no rule of T makes: the files configured with the build (libc++'s
    __config_site and __assertion_handler, which upstream installs
    beside the headers T copies), and put T's copies where upstream
    installs them.  The component is the one whose install script
    installs most of T's files."""
    if not t.files:
        return

    def real(d, s):
        # The files a copy may be installed from: the copy in the
        # build tree, or its source.
        r = [os.path.join(builddir, d)]
        if s.startswith('@S/'):
            r.append(os.path.join(srcroot, s[3:]))
        elif s.startswith(('@B/', '@K/')):
            r.append(os.path.join(builddir, s[3:]))
        return [resolve(os.path.normpath(p), builddir) for p in r]

    every = install_files(builddir)
    # Where upstream installs each file, by its source: the install
    # script names a copy in the build tree or its source, may install
    # it elsewhere (compiler-rt installs include/orc_rt/c_api.h as
    # include/orc/c_api.h), and in more than one place (clang's
    # generated hlsl headers go to include and include/hlsl).
    to = {}
    for files in every.values():
        for dest, src in files.items():
            to.setdefault(resolve(os.path.normpath(src), builddir),
                          set()).add(dest)
    best, comp = 0, None
    for c, files in every.items():
        srcs = {resolve(os.path.normpath(p), builddir)
                for p in files.values()}
        n = sum(1 for d, s in t.files
                if any(r in srcs for r in real(d, s)))
        if n > best:
            best, comp = n, files
    if not comp or best * 2 < len(t.files):
        return
    # A copy upstream does not install (MemProfData.inc) is not
    # installed.
    out = []
    for d, s in t.files:
        dests = set()
        for r in real(d, s):
            dests |= to.get(r, set())
        out.extend((dest, s) for dest in sorted(dests))
    t.files = out
    # What the build configures beside copies (__config_site beside
    # libc++'s headers); a target that copies nothing, such as a
    # stamp's export list, gets nothing more.
    if not any(src.startswith(('@S/', '@B/')) for _, src in t.files):
        return
    have = {d for d, _ in t.files}
    for dest, src in sorted(comp.items()):
        if dest in have:
            continue
        src = os.path.normpath(src)
        if src.startswith(srcroot + '/'):
            t.files.append((dest, '@S/' + os.path.relpath(src, srcroot)))
            continue
        if not src.startswith(builddir + '/'):
            raise CMakeError('%s: installs %s, outside the trees'
                             % (t.name, src))
        b = os.path.relpath(src, builddir)
        if _ninja(builddir, '-t', 'commands', '-s', b).strip() or \
                not os.path.exists(src):
            raise CMakeError('%s: installs %s, which the build makes'
                             % (t.name, b))
        t.kept.append(b)
        t.files.append((dest, '@K/' + b))


def _from_sources_only(builddir, dest, srcroot):
    """Whether ninja makes DEST from files of the source tree only."""
    inputs, state = [], None
    for line in _ninja(builddir, '-t', 'query', dest).splitlines()[1:]:
        w = line.strip()
        if w.startswith('input:'):
            state = 'in'
        elif w == 'outputs:':
            state = None
        elif state == 'in' and w:
            inputs.append(w.lstrip('|').strip())
    root = os.path.abspath(srcroot) + '/'
    return bool(inputs) and all(os.path.isabs(i) and
                                os.path.normpath(i).startswith(root)
                                for i in inputs)


def _ldscript(builddir, art, name):
    """What the linker script lib<NAME>.so beside ART links besides
    the library itself; [] where lib<NAME>.so is the library."""
    p = os.path.join(builddir, os.path.dirname(art), 'lib%s.so' % name)
    try:
        with open(p, 'rb') as f:
            head = f.read(4096)
    except OSError:
        return []
    m = re.match(rb'\s*INPUT\s*\(([^)]*)\)\s*$', head)
    if not m:
        return []
    words = m.group(1).decode().split()
    if not words or not re.match(r'lib%s\.so\.\d+$' % re.escape(name),
                                 words[0]):
        raise CMakeError('lib%s.so: a linker script not naming the '
                         'library first: %s' % (name, ' '.join(words)))
    return words[1:]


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
    library's order.  The static library may carry more: whole flag
    groups the shared one has not (libc++.a carries libc++abi's
    objects, which libc++.so links as a library); those sources are
    marked static_only."""
    st, sh = (b, a) if a.shared else (a, b)
    differ = CMakeError('lib%s: static and shared builds differ (%s, %s)'
                        % (a.name, a.upstream_targets[0],
                           b.upstream_targets[0]))
    # Flag groups are named per target: match the static library's to
    # the shared one's by their flags.
    shf = _nopic(sh.langflags, sh.upstream_targets[0])
    stf = _nopic(st.langflags, sh.upstream_targets[0])
    shpaths = {s.path for s in sh.sources}
    rename, extra_groups = {}, set()
    for g, f in stf.items():
        same = [h for h, hf in shf.items() if hf == f]
        users = {s.path for s in st.sources if s.group == g}
        if same and (users & shpaths or not users):
            rename[g] = same[0]
        elif users and not users & shpaths:
            extra_groups.add(g)
        else:
            raise differ
    extra = [s for s in st.sources if s.group in extra_groups]
    rest = [s for s in st.sources if s.group not in extra_groups]
    # Archive member order means nothing (the linker pulls members by
    # symbol); the shared library's link order is kept.
    if sorted((s.path, rename[s.group], s.flags) for s in rest) != \
            sorted((s.path, s.group, s.flags) for s in sh.sources):
        raise differ
    names = {s.name for s in sh.sources}
    langflags = dict(sh.langflags)
    for g in sorted(extra_groups):
        lang = re.sub(r'_\d+$', '', g)
        n = 2
        while '%s_%d' % (lang, n) in langflags:
            n += 1
        new = '%s_%d' % (lang, n)
        langflags[new] = st.langflags[g]
        for s in extra:
            if s.group == g:
                s.group = new
    for s in extra:
        if s.name in names:
            raise CMakeError('lib%s: static-only %s has the name of a '
                             'shared source' % (a.name, s.path))
        s.static_only = True
    s, t = sh, st
    s.sources = s.sources + extra
    # The static library's flags (without -fPIC: bsd.lib.mk adds it
    # to the shared objects).
    s.langflags = {g: (st.langflags[next(k for k, v in rename.items()
                                          if v == g)]
                       if g in rename.values() else f)
                   for g, f in langflags.items()}
    s.static = True
    s.kept = sorted(set(s.kept) | set(t.kept))
    s.built = sorted(set(s.built) | set(t.built))
    s.upstream_targets += t.upstream_targets
    s.upstream_dirs = sorted(set(s.upstream_dirs) | set(t.upstream_dirs))
    return s
