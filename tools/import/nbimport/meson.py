"""meson reader: what a configured and built meson tree builds.

The caller configures upstream with meson (a cross file for the
target, the options recorded beside the results) and builds it; this
reader reads meson's introspection data (meson-info/intro-targets.json)
and ninja's graph and logs (ninjagraph.py), as the CMake reader does.

    targets = read(builddir, srcroot)

For each library and program it gives a Target (desc.py), as
cmake.py does: sources (relative to SRCROOT) in link order with their
flags grouped into named sets, libs/syslibs/ldflags, the version,
kept files (configure_file's output) and built files with their rules.

What meson adds:
  - a target's compile parameters hold its include directories as
    absolute -I paths, and project arguments such as `-include
    <builddir>/config.h'; build-tree ones become @K/ (kept) or @O/
    (made by the build), source-tree ones source-root relative;
  - custom targets whose command runs no program of the build (a
    Python generator, as libdrm's gen_table_fourcc.py) cannot run
    under build.sh: their outputs are made at import time and kept,
    and Target.importgen records the command;
  - which source an object comes from is taken from ninja's compile
    edge, not from meson's object naming;
  - `link_with' libraries appear in the link arguments as build-tree
    paths, and become libs; --start-group/--end-group, -soname,
    $ORIGIN and build-tree rpaths and -fuse-ld are left to BSD make.

A shared library's -fPIC is dropped (BSD make compiles the shared
objects PIC itself).  Meson's both_libraries gives one
library, static and shared, as cmake.py merges a pair.

Generated sources (files a custom target makes that a target compiles,
or lists for order, as headers) made at import time are kept and
compiled from the kept directory (@K/), as cmake.py keeps configured
sources; one made by a program of the build is not handled yet.

Rust targets become crates (desc.Crate), all in one Target, 'rust':
rustc compiles a crate as a whole, from its first source, and make
runs one per crate.  What a crate reads is in ninja's deps log; a
build-tree file among that (bindgen's output, a generated module) is
kept.  meson's native targets (procedural macros and the crates in
them) are the build host's.  The C libraries meson has rustc record
for a crate (-l, -L) are dropped: the shared library that takes the
crate's archive links them itself.  Crates of other projects come from
the directory CRATES, not from the source tree.

A cross build's sysroot (the compiler's --sysroot) is the destdir:
its /usr/include, which pkg-config adds for dependencies, is the
compiler's default and dropped; other directories in it become @D/<dir>
(${DESTDIR}/<dir> in the Makefiles); a shared library in it linked by
path is a system library (-l<name>); a library directory in it other
than /usr/lib is searched (-L) and set as a run-time path.
"""

import json
import re
import os
import shlex
import sys

from .desc import Crate, Source, Target
from .ninjagraph import (DROP, PIC, ReadError, _Copies, _check_paths,
                         _includes, _libname, _mark, _ninja, add_sources,
                         resolve, rules_of, common_flags, link_objects, link_only,
                         set_version)

MesonError = ReadError

LANGS = {'c': 'C', 'cpp': 'CXX'}
# Generated files a target compiles; any other it lists (headers,
# tables) only so that they are made first.
COMPILED = ('.c', '.cc', '.cpp', '.cxx', '.C', '.S', '.s')
# Where the sysroot's libraries are found without -L or a run-time path.
SYSLIBDIRS = ('lib', 'usr/lib')
KINDS = ('shared library', 'shared module', 'static library', 'executable')


def _intro(builddir):
    f = os.path.join(builddir, 'meson-info', 'intro-targets.json')
    try:
        with open(f) as fp:
            return json.load(fp)
    except FileNotFoundError:
        raise MesonError('%s: no meson introspection data (configure the '
                         'tree with meson first)' % builddir)


def _command(builddir, rel):
    cmd = _ninja(builddir, '-t', 'commands', '-s', rel).strip()
    return cmd.splitlines()[-1] if cmd else ''


def _sysroot(intro):
    """The compilers' --sysroot (one for the whole build), or None."""
    roots = set()
    for j in intro:
        for ts in j['target_sources']:
            for a in ts.get('compiler', []):
                if a.startswith('--sysroot='):
                    roots.add(os.path.realpath(a[len('--sysroot='):]))
    if len(roots) > 1:
        raise MesonError('compilers with different sysroots: %s'
                         % ' '.join(sorted(roots)))
    return roots.pop() if roots else None


def _under(p, root):
    return root is not None and (p == root or p.startswith(root + '/'))


def _carry(out):
    """Whatever links a static library that carries others (link_whole
    of static libraries) links them right after it, whole where it links
    the carrier whole: BSD make archives a library's own objects only."""
    def expand(lib, seen):
        c = out.get('lib' + lib)
        res = []
        for x in (c.carries if c else []):
            if x in seen:
                continue
            seen.add(x)
            res.append(x)
            res += expand(x, seen)
        return res
    for t in out.values():
        if not any(out.get('lib' + l) and out['lib' + l].carries
                   for l in t.libs):
            continue
        libs = []
        for lib in t.libs:
            libs.append(lib)
            for x in expand(lib, {lib}):
                libs.append(x)
                t.libkinds.setdefault(x, 'a')
                if lib in t.whole and x not in t.whole:
                    t.whole.append(x)
        t.libs = libs


def _object_archive(o):
    """The archive whose objects directory (<archive>.p/) holds object
    O, a path relative to the build directory; None if none does."""
    m = re.match(r'^(.*?\.a)\.p/', o)
    return m.group(1) if m else None


# Where vendor puts the files of dist/ that import.conf's patches
# change, below the build directory.
PATCHED = 'patched/'


def _sources_of_objects(builddir, objs):
    """{object: absolute source path} from ninja's compile edges."""
    out = {}
    for i in range(0, len(objs), 500):
        out.update(_query_sources(builddir, objs[i:i + 500]))
    return out


def _query_sources(builddir, objs):
    out = {}
    cur, take = None, False
    for line in _ninja(builddir, '-t', 'query', *objs).splitlines():
        if line and not line[0].isspace():
            cur, take = line.rstrip(':'), False
        elif line.strip().startswith('input:'):
            take = True
        elif take and line.startswith('    ') and cur not in out:
            src = line.strip()
            if not src.startswith('|'):
                out[cur] = resolve(os.path.normpath(
                    os.path.join(builddir, src)), builddir)
            take = False
    return out


def _patched_headers(builddir):
    """[(object, file)]: the patched files C and C++ sources include.
    The emitted build searches dist/, where they are as upstream has
    them."""
    out, obj = [], None
    links = os.path.basename(builddir) + '.src/'
    for line in _ninja(builddir, '-t', 'deps').splitlines():
        if line and not line[0].isspace():
            obj = line.split(':')[0]
            continue
        f = os.path.normpath(os.path.join(builddir, line.strip()))
        name = f.partition('/' + links)[2]
        if name and re.search(r'\.(c|cc|cpp|cxx)\.o$', obj) and \
                os.path.splitext(f)[1] not in COMPILED and \
                os.path.exists(os.path.join(builddir, PATCHED, name)):
            out.append((obj, name))
    return out


def read(builddir, srcroot, warn=None, targets=None, crates=None,
         external=(), only=None, without=()):
    """{key: Target} for the libraries and programs of BUILDDIR, whose
    sources are under SRCROOT; with TARGETS (meson target names), only
    those and the libraries they link with.  CRATES: the directory of
    imported Rust crates.  EXTERNAL, ONLY and WITHOUT are import.conf's
    (config.py)."""
    warn = warn or (lambda m: print('meson: %s' % m, file=sys.stderr))
    builddir = os.path.realpath(builddir)
    srcroot = os.path.realpath(srcroot)
    intro = _intro(builddir)
    sysroot = _sysroot(intro)
    byfile = {}
    for j in intro:
        for f in j['filename']:
            byfile[os.path.realpath(f)] = j
    tools = {os.path.realpath(j['filename'][0]): j['name'] for j in intro
             if j['type'] == 'executable'}
    copies = _Copies(builddir, srcroot, warn, owner=r'^(.*?)\.p/')
    if os.path.isdir(os.path.join(builddir, PATCHED)):
        for obj, name in _patched_headers(builddir):
            raise MesonError('%s: includes the patched %s; only patched '
                             'sources are handled' % (obj, name))

    # Outputs of commands build.sh cannot run: made at import time.
    importgen = {}
    for j in intro:
        if j['type'] != 'custom':
            continue
        for f in j['filename']:
            rel = os.path.relpath(f, builddir)
            argv = shlex.split(_command(builddir, rel))
            # meson wraps a command that captures its output or sets
            # its environment: `meson --internal exe ... -- argv'.
            wrapped = '--internal' in argv[:3] and '--' in argv
            capture = None
            if wrapped:
                pre = argv[:argv.index('--')]
                if '--capture' in pre:
                    capture = pre[pre.index('--capture') + 1]
                argv = argv[argv.index('--') + 1:]
            prog = argv[0] if argv else ''
            if os.path.realpath(os.path.join(builddir, prog)) in tools:
                if wrapped:
                    raise MesonError('%s: made by a wrapped command (output '
                                     'capture or environment), not handled '
                                     'yet' % rel)
                continue
            copies.importtime.add(os.path.realpath(f))
            # The interpreter by name: its path is the importing host's.
            def path(a):
                p = os.path.normpath(os.path.join(builddir, a))
                if _under(p, sysroot) and not _under(p, builddir) and \
                        not _under(p, srcroot):
                    return '@D/' + os.path.relpath(p, sysroot)
                return _mark(p, builddir, srcroot)

            def word(a):
                # A path, alone or joined to an option (--defines=PATH;
                # not -DNAME=a/b, which names no file).
                opt, eq, val = a.partition('=')
                if a.startswith('-') and eq and '/' in val:
                    if os.path.exists(os.path.join(builddir, val)):
                        return opt + '=' + path(val)
                    return a
                # A directory joined to its option letter (glslang's
                # -I/dir).
                if re.match(r'-[A-Za-z]/', a) and \
                        os.path.exists(a[2:]):
                    return a[:2] + path(a[2:])
                if '/' in a and not a.startswith('-'):
                    return path(a)
                return a
            # A prefix map only takes the importing host's paths out.
            words = [os.path.basename(prog)] + [
                word(a) for a in argv[1:] if not re.match(
                    r'-f(debug|file|macro)-prefix-map=', a)]
            if capture is not None:
                words += ['>', _mark(os.path.normpath(
                    os.path.join(builddir, capture)), builddir, srcroot)]
            if os.path.basename(words[0]) == 'bindgen' and '--' in words:
                # The rest is the C compiler's, with the importing
                # machine's paths.
                words = words[:words.index('--')]
            importgen[rel] = ' '.join(words)

    def linkargs(j):
        for ts in j['target_sources']:
            if 'linker' in ts:
                return ts['parameters']
        return []

    def deps(j):
        """The libraries of the build J links with, and those whose
        objects a static library J holds (link_whole); the crates a
        crate uses."""
        out = []
        if _rust(j):
            for _, f in _externs(_rust(j)['parameters']):
                out.append(byfile[os.path.realpath(
                    os.path.join(builddir, f))])
            return out
        for a in linkargs(j):
            f = os.path.realpath(os.path.join(builddir, a))
            if not a.startswith('-') and f in byfile:
                out.append(byfile[f])
        if j['type'] == 'static library':
            own = os.path.relpath(j['filename'][0], builddir)
            for o in link_objects(builddir, own):
                arch = _object_archive(o)
                if arch is None or arch == own:
                    continue
                f = os.path.realpath(os.path.join(builddir, arch))
                if f in byfile and byfile[f] not in out:
                    out.append(byfile[f])
        return out

    # By meson's target id: names can repeat (Mesa's glcpp is a
    # library and a program).
    if targets is not None:
        ids = {j['id']: j for j in intro}
        named = {}
        for j in intro:
            if j['type'] in KINDS:
                named.setdefault(j['name'], []).append(j['id'])
        want, todo = set(), []
        for n in targets:
            if n not in named:
                raise MesonError('no meson target %s' % n)
            if len(named[n]) > 1:
                raise MesonError('meson target %s is ambiguous' % n)
            todo += named[n]
        while todo:
            i = todo.pop()
            if i not in want:
                want.add(i)
                todo += [d['id'] for d in deps(ids[i])]
    else:
        want = {j['id'] for j in intro}

    out, halves, rust = {}, [], []
    for j in intro:
        if j['id'] not in want or j['type'] not in KINDS:
            continue
        if _rust(j):
            rust.append(j)
            continue
        if _static_half(j, builddir, byfile):
            halves.append(j)
            continue
        key, t = _target(j, builddir, srcroot, copies, warn, byfile,
                         linkargs(j), importgen, sysroot, external)
        if key in out:
            raise MesonError('%s: two targets make %s' % (j['name'], key))
        out[key] = t
    # both_libraries: the static library is the shared one's objects
    # in an archive (b_staticpic); BSD make builds both from one
    # Makefile, the archive's objects not PIC.
    for j in halves:
        ln = _libname(j['filename'][0])
        t = out.get('lib' + ln[0]) if ln else None
        if t is None or not t.shared:
            raise MesonError('%s: the static half of no shared library '
                             'read' % j['name'])
        t.static = True
        t.upstream_targets.append(j['name'])
    _carry(out)
    for t in out.values():
        t.langflags = {g: [f for f in fl if f not in without]
                       for g, fl in t.langflags.items()}
        # What upstream links to more than need it.
        t.libs = [x for x in t.libs if x not in (only or {}) or
                  set(t.upstream_targets) & set(only[x])]
        t.syslibs = [x for x in t.syslibs if x not in (only or {}) or
                     set(t.upstream_targets) & set(only[x])]
    if rust:
        t = out['rust'] = _crates(rust, builddir, srcroot, crates, byfile,
                                  importgen)
        for c in t.crates:
            if c.type == 'staticlib' and 'lib' + c.name in out:
                raise MesonError('%s: a crate and a library of that name'
                                 % c.name)
    rules = {}
    for t in out.values():
        for tool in rules_of(t, builddir, srcroot, tools, rules):
            if not any(j['id'] in want for j in intro
                       if j['type'] == 'executable' and j['name'] == tool):
                raise MesonError('%s: a file it reads is made by %s; read '
                                 'that target too' % (t.name, tool))
    for t in _install_files(builddir, srcroot):
        if t.name in out:
            raise MesonError('%s: a target of that name' % t.name)
        out[t.name] = t
    _check_paths(out, builddir, srcroot, *([sysroot] if sysroot else []))
    return out


# What meson installs besides targets, read; the rest it may install
# is refused until an import needs it.
_FILE_SECTIONS = ('configure', 'data', 'headers')
_OTHER_SECTIONS = ('install_subdirs', 'symlinks', 'custom', 'emptydir')


def _install_files(builddir, srcroot):
    """'files' targets (install-<tag>) for what the configuration
    installs besides its targets, whichever targets are read: headers,
    configured files and data, at paths under the
    install prefix.  A source file is installed from the source tree
    (@S/); a file meson's configure writes (a pkg-config file) is kept
    (@K/), and so is one a custom target makes and installs, built
    here; any other file the build makes is refused."""
    info = os.path.join(builddir, 'meson-info')
    try:
        with open(os.path.join(info, 'intro-install_plan.json')) as f:
            plan = json.load(f)
        with open(os.path.join(info, 'intro-buildoptions.json')) as f:
            opts = {o['name']: o['value'] for o in json.load(f)}
    except FileNotFoundError:
        return []
    for sec in _OTHER_SECTIONS:
        if plan.get(sec):
            raise MesonError('installs %s (%s): not read'
                             % (sec, next(iter(plan[sec]))))
    prefix = opts['prefix']
    out = {}
    for sec in _FILE_SECTIONS:
        for src, e in sorted(plan.get(sec, {}).items()):
            dest = e['destination']
            m = re.fullmatch(r'\{(\w+)\}/(.*)', dest)
            if not m or not isinstance(opts.get(m.group(1)), str):
                raise MesonError('%s: install destination %s' % (src, dest))
            d = opts[m.group(1)]
            d = os.path.normpath(os.path.join(prefix, d, m.group(2)))
            rel = os.path.relpath(d, prefix)
            if d.startswith('/etc/'):
                rel = d                 # -Dsysconfdir=/etc
            elif rel.startswith('..'):
                raise MesonError('%s: installed at %s, outside the prefix '
                                 '%s' % (src, d, prefix))
            tag = e.get('tag') or 'files'
            t = out.get(tag)
            if t is None:
                t = out[tag] = Target('files', 'install-' + tag)
                t.upstream_targets = []
            src = os.path.realpath(src)
            if _under(src, srcroot):
                t.files.append((rel, '@S/' + os.path.relpath(src, srcroot)))
            elif _under(src, builddir):
                b = os.path.relpath(src, builddir)
                # A file configure wrote is known to ninja when a
                # compile reads it (libva's va_version.h), but no edge
                # makes it.
                if re.search(r'^  input:', _ninja(builddir, '-t', 'query', b),
                             re.M):
                    raise MesonError('%s: installs %s, which the build '
                                     'makes' % (t.name, b))
                t.files.append((rel, '@K/' + b))
                t.kept.append(b)
            else:
                raise MesonError('%s: installs %s, in neither tree'
                                 % (t.name, src))
    # A file a custom target makes and installs (a Vulkan driver's ICD
    # manifest, written by a Python step): made at import and kept,
    # as other outputs of commands build.sh cannot run.  Libraries and
    # programs among the installed targets are the targets themselves.
    with open(os.path.join(info, 'intro-targets.json')) as f:
        custom = {os.path.realpath(o) for j in json.load(f)
                  if j['type'] == 'custom' for o in j['filename']}
    for src, e in sorted(plan.get('targets', {}).items()):
        src = os.path.realpath(src)
        if src not in custom:
            continue
        dest = e['destination']
        m = re.fullmatch(r'\{(\w+)\}/(.*)', dest)
        if not m or not isinstance(opts.get(m.group(1)), str):
            raise MesonError('%s: install destination %s' % (src, dest))
        d = os.path.normpath(os.path.join(prefix, opts[m.group(1)],
                                          m.group(2)))
        rel = os.path.relpath(d, prefix)
        if d.startswith('/etc/'):
            rel = d
        elif rel.startswith('..'):
            raise MesonError('%s: installed at %s, outside the prefix '
                             '%s' % (src, d, prefix))
        b = os.path.relpath(src, builddir)
        _ninja(builddir, b)
        with open(src, 'rb') as f:
            data = f.read()
        for tree in (builddir, srcroot):
            if tree.encode() in data:
                raise MesonError('%s: installed file names a path of '
                                 'the configuring machine' % b)
        tag = e.get('tag') or 'files'
        t = out.get(tag)
        if t is None:
            t = out[tag] = Target('files', 'install-' + tag)
            t.upstream_targets = []
        t.files.append((rel, '@K/' + b))
        t.kept.append(b)
    for t in out.values():
        t.files.sort()
        t.kept.sort()
    return [out[k] for k in sorted(out)]


def _static_half(j, builddir, byfile):
    """Whether J is a static library made only of a shared library's
    objects (meson's both_libraries)."""
    if j['type'] != 'static library' or any(
            'language' in ts for ts in j['target_sources']):
        return False
    rel = os.path.relpath(j['filename'][0], builddir)
    objs = link_objects(builddir, rel)
    owners = {o.split('.p/')[0] for o in objs}
    if len(owners) != 1:
        return False
    shared = owners.pop()
    if os.path.realpath(os.path.join(builddir, shared)) not in byfile:
        return False
    if sorted(objs) != sorted(link_objects(builddir, shared)):
        raise MesonError('%s: made of only some of %s\'s objects'
                         % (j['name'], shared))
    return True


def _marked(p, what, builddir, srcroot, copies, kept, built, target):
    """A file of the trees named in a flag: a source path, @O/ made
    by the build, @K/ kept."""
    if p.startswith(builddir + '/'):
        rel = os.path.relpath(p, builddir)
        kind, src = copies.origin(p)
        if kind == 'copy':
            return os.path.relpath(src, srcroot)
        if kind == 'built':
            built.add(rel)
            return '@O/' + rel
        kept.add(rel)
        return '@K/' + rel
    if p.startswith(srcroot + '/'):
        return os.path.relpath(p, srcroot)
    raise MesonError('%s: %s names %s, outside the trees'
                     % (target, what, p))


def _flags(params, builddir, srcroot, copies, kept, built, target, warn,
           shared, sysroot=None):
    """A source's compile parameters, paths marked."""
    out, i = [], 0
    while i < len(params):
        a = params[i]
        if a in DROP or a.startswith('-fdiagnostics-color'):
            i += 1
            continue
        if shared and a in PIC:
            i += 1
            continue
        if a.startswith(('-I', '-isystem')):
            # Joined or separate; relative to the build directory,
            # where meson runs compiles.
            sysinc = a.startswith('-isystem')
            opt = '-isystem' if sysinc else '-I'
            p, n = a[len(opt):], 1
            if not p and i + 1 < len(params):
                p, n = params[i + 1], 2
            p = resolve(os.path.realpath(os.path.join(builddir, p)),
                        builddir)
            if _under(p, sysroot) and not _under(p, builddir) and \
                    not _under(p, srcroot):
                d = os.path.relpath(p, sysroot)
                if d != 'usr/include':
                    out.append(opt + '@D/' + d)
                i += n
                continue
            if not (p == builddir or p.startswith(builddir + '/') or
                    p.startswith(srcroot + '/') or p == srcroot):
                raise MesonError('%s: include directory %s is outside the '
                                 'trees' % (target, p))
            out += _includes([(p, sysinc)], copies, kept, built, target,
                             warn)
            i += n
            continue
        if a == '-include' and i + 1 < len(params):
            p = os.path.realpath(os.path.join(builddir, params[i + 1]))
            out.append('-include' + _marked(p, '-include', builddir,
                                            srcroot, copies, kept, built,
                                            target))
            i += 2
            continue
        m = re.fullmatch(r'(-D\w+=)"(/[^"]*)"', a)
        if m and (_under(m[2], builddir) or _under(m[2], srcroot)):
            # A file named in a macro (libglvnd's MAPI_ABI_HEADER).
            p = os.path.realpath(m[2])
            f = _marked(p, a, builddir, srcroot, copies, kept, built,
                        target)
            out.append('%s"%s"' % (m[1], f if f.startswith('@')
                                    else '@S/' + f))
            i += 1
            continue
        m = re.fullmatch(r'(-D\w+=)"(/[^"]*)"', a)
        if m:
            # Where the installed system has something.
            p = m[2]
            if _under(p, sysroot):
                p = '/' + os.path.relpath(p, sysroot)
            out.append('%s"%s"' % (m[1], _installed_md(p)))
            i += 1
            continue
        out.append(a)
        i += 1
    return out


def _target(j, builddir, srcroot, copies, warn, byfile, largs, importgen,
            sysroot=None, external=()):
    art = j['filename'][0]
    rel = os.path.relpath(art, builddir)
    owner = rel                        # its objects are in <rel>.p/
    shared = j['type'] == 'shared library'
    kept, built = set(), set()
    srcs, langs = {}, set()
    for ts in j['target_sources']:
        if 'language' not in ts:
            continue
        if ts['language'] not in LANGS:
            raise MesonError('%s: %s sources are not handled'
                             % (j['name'], ts['language']))
        lang = LANGS[ts['language']]
        langs.add(lang)
        fl = _flags(ts['parameters'], builddir, srcroot, copies, kept,
                    built, owner, warn, shared, sysroot)
        for p in ts['sources']:
            p = os.path.realpath(p)
            if _under(p, os.path.join(builddir, PATCHED[:-1])):
                r = os.path.relpath(p, builddir)
                kept.add(r)
                r = '@K/' + r
            elif p.startswith(srcroot + '/'):
                r = os.path.relpath(p, srcroot)
            else:
                raise MesonError('%s: source %s is not in the source tree'
                                 % (j['name'], p))
            src = Source(r, os.path.basename(r))
            src.owner = j['name']
            srcs[p] = (src, lang, fl)
        for p in ts.get('generated_sources', []):
            p = os.path.realpath(os.path.join(builddir, p))
            r = os.path.relpath(p, builddir)
            if p not in copies.importtime:
                raise MesonError('%s: generated source %s is made by a '
                                 'program of the build; not handled yet'
                                 % (j['name'], r))
            kept.add(r)
            if os.path.splitext(p)[1] not in COMPILED:
                continue            # listed for order: kept, not compiled
            src = Source('@K/' + r, os.path.basename(r))
            src.owner = j['name']
            srcs[p] = (src, lang, fl)
    # Link order: ninja's link edge, each object's source from its
    # compile edge.
    objs = link_objects(builddir, rel)
    if not objs and '-Wl,--whole-archive' not in largs:
        raise MesonError('%s: no objects in the link of %s'
                         % (j['name'], rel))
    # A static library linking others whole holds their objects: it
    # carries those libraries instead (Target.carries).
    carries = []
    if j['type'] == 'static library':
        mine = []
        for o in objs:
            arch = _object_archive(o)
            if arch is None or arch == rel:
                mine.append(o)
                continue
            f = os.path.realpath(os.path.join(builddir, arch))
            ln = _libname(f) if f in byfile else None
            if not ln or ln[1] != 'a':
                raise MesonError('%s: object %s of no static library of '
                                 'the build' % (j['name'], o))
            if ln[0] not in carries:
                carries.append(ln[0])
        objs = mine
    of = _sources_of_objects(builddir, objs)
    order = []
    for o in objs:
        p = of.get(o)
        if p is None:
            raise MesonError('%s: ninja knows no compile of %s'
                             % (j['name'], o))
        if p not in srcs:
            raise MesonError('%s: object %s from %s, not one of its '
                             'sources' % (j['name'], o, p))
        order.append(srcs.pop(p))
    if srcs:
        raise MesonError('%s: %s not in the link' % (j['name'],
                                                     next(iter(srcs))))
    lf = common_flags(order)
    if j['type'] == 'executable':
        key, t = j['name'], Target('prog', os.path.basename(art))
    else:
        ln = _libname(art)
        m = re.fullmatch(r'([^/]+)\.so', os.path.basename(art))
        if not ln and m and j['type'] in ('shared library',
                                           'shared module'):
            # Named without lib (name_prefix : ''): a module programs
            # load by name, not one they link (libgbm's dri_gbm.so).
            ln = (m.group(1), 'so', [])
            module = True
        else:
            module = False
        if not ln:
            raise MesonError('%s: library name %s' % (j['name'], art))
        key, t = ('' if module else 'lib') + ln[0], Target('lib', ln[0])
        t.module = module
        if ln[1] == 'so':
            t.shared = True
            if ln[2]:
                set_version(t, ln[2], '%s (%s)' % (j['name'], rel))
            else:
                # Upstream gives it none, its release in its name
                # instead (Mesa's libgallium-26.3.1.so, which only
                # Mesa's own libraries link): NetBSD's starts at 0.0.
                set_version(t, ['0', '0'], j['name'])
                t.unversioned = True
        else:
            t.static = True
    add_sources(t, order, lf)
    t.kept = sorted(kept)
    t.built = sorted(built)
    t.importgen = {f: c for f, c in importgen.items() if f in kept}
    # The language meson links in: C++ for a library of C sources
    # with C++ in its archives (Mesa's libgallium).
    linker = [ts['linker'] for ts in j['target_sources'] if 'linker' in ts]
    if linker:
        t.linklang = ('CXX' if os.path.basename(linker[0][0]).endswith('++')
                      else 'C')
    else:
        t.linklang = 'CXX' if 'CXX' in langs else 'C'
    t.upstream_targets = [j['name']]
    _link(t, j, largs, builddir, srcroot, byfile, sysroot, external)
    t.carries = carries
    link_only(t)
    return key, t


def _rust(j):
    """The Rust compile of target J, or None."""
    for ts in j['target_sources']:
        if ts.get('language') == 'rust':
            return ts
    return None


def _externs(params):
    """[(crate name, file)] of rustc's --extern arguments."""
    return [tuple(b.split('=', 1)) for a, b in zip(params, params[1:])
            if a == '--extern' and '=' in b]


# rustc's code generation options meson sets that are <bsd.rust.mk>'s
# business, and those about a link, which a crate's archive has none of.
_RUSTC_DROP = ('debug-assertions=', 'overflow-checks=', 'embed-bitcode=',
               'metadata=', 'linker=', 'link-arg=', 'link-args=',
               'prefer-dynamic', 'debuginfo=')


def _crate(j, builddir, srcroot, crates):
    """Target J, a crate; its deps are files yet."""
    ts = _rust(j)
    rel = os.path.relpath(j['filename'][0], builddir)
    c = Crate('', '', '', ts.get('machine') == 'build', '', '')
    p, i = ts['parameters'], 0
    while i < len(p):
        a, i = p[i], i + 1
        if a.startswith(('--color', '-l', '-L')) or a in ('-g', '-O'):
            # -L alone takes the next argument.
            i += a == '-L'
            continue
        if a in ('--crate-type', '--crate-name', '--edition', '--emit',
                 '--cap-lints', '--cfg', '--check-cfg', '--extern', '-C'):
            v, i = p[i], i + 1
        elif re.match(r'(--(crate-type|crate-name|edition|emit|cap-lints|'
                      r'cfg|check-cfg|extern)=|-C.)', a):
            a, v = (('-C', a[2:]) if a.startswith('-C') else
                    tuple(a.split('=', 1)))
        elif re.fullmatch(r'-[AWDF][\w:-]+', a):
            c.flags.append(a)
            continue
        else:
            raise MesonError('%s: rustc argument %s' % (j['name'], a))
        if a == '--crate-type':
            c.type = v
        elif a == '--crate-name':
            c.name = v
        elif a == '--edition':
            c.edition = v
        elif a == '--cap-lints':
            c.lints = v
        elif a in ('--cfg', '--check-cfg'):
            c.flags += [a, v]
        elif a == '-C':
            if v.startswith('opt-level='):
                c.opt = v.split('=')[1]
            elif not v.startswith(_RUSTC_DROP):
                c.flags += [a, v]
    if c.type not in ('rlib', 'staticlib', 'proc-macro'):
        raise MesonError('%s: crate type %s' % (j['name'], c.type))

    # So with a compiler for the build host itself, too.
    c.host = c.host or c.type == 'proc-macro'

    def place(f):
        f = os.path.realpath(resolve(os.path.normpath(
            os.path.join(builddir, f)), builddir))
        if _under(f, builddir):
            return '@K/' + os.path.relpath(f, builddir)
        if _under(f, srcroot):
            return os.path.relpath(f, srcroot)
        if crates and _under(f, os.path.realpath(crates)):
            return '@C/' + os.path.relpath(f, os.path.realpath(crates))
        raise MesonError('%s: reads %s, outside the trees' % (j['name'], f))
    structured = rel + '.p/structured/'

    def read_from(f):
        """place(), of what meson copied F from if F is one of its
        structured sources."""
        f = os.path.normpath(f)
        if not f.startswith(structured):
            return place(f), place(f)
        q = _ninja(builddir, '-t', 'query', f).splitlines()
        ins = q[q.index(next(l for l in q if l.startswith('  input:'))) + 1:]
        c.files[f[len(structured):]] = place(ins[0].strip())
        return '@F/' + f[len(structured):], place(ins[0].strip())
    # Its first source is the last argument.
    root = shlex.split(_command(builddir, rel))[-1]
    c.root = read_from(root)[0]
    deps = [l.strip() for l in
            _ninja(builddir, '-t', 'deps', rel).splitlines()[1:]
            if l.strip()]
    reads = [read_from(f) for f in deps]
    if not c.root.startswith(('@K/', '@F/')) and any(
            r.startswith('@K/' + PATCHED) for _, r in reads):
        # A patched file is kept, the others are the source tree's:
        # they are put together as structured sources are.
        top = os.path.dirname(os.path.normpath(root))
        reads = []
        for f in map(os.path.normpath, deps):
            name = os.path.relpath(f, top)
            if name.startswith('../'):
                raise MesonError('%s: reads %s, outside its directory'
                                 % (j['name'], f))
            c.files[name] = place(f)
            reads.append(('@F/' + name, place(f)))
        c.root = '@F/' + os.path.basename(root)
    if c.root not in [r for r, _ in reads]:
        raise MesonError('%s: not built, no deps of %s' % (j['name'], rel))
    c.kept = sorted(r[3:] for _, r in reads if r.startswith('@K/'))
    if c.kept and not c.root.startswith(('@K/', '@F/')):
        raise MesonError('%s: a crate of the source tree reads %s of the '
                         'build tree' % (j['name'], c.kept[0]))
    return c


def _crates(js, builddir, srcroot, crates, byfile, importgen):
    """The one Target of the crates JS, each after those it uses."""
    made = {j['id']: _crate(j, builddir, srcroot, crates)
            for j in js}
    names = [c.name for c in made.values()]
    for c in made.values():
        c.id = c.name
        if names.count(c.name) > 1 and c.host:
            c.id = 'host-' + c.name
    ids = [c.id for c in made.values()]
    if len(set(ids)) < len(ids):
        raise MesonError('two crates of one name: %s' % ' '.join(sorted(
            {i for i in ids if ids.count(i) > 1})))
    for j in js:
        c = made[j['id']]
        for name, f in _externs(_rust(j)['parameters']):
            d = made[byfile[os.path.realpath(
                os.path.join(builddir, f))]['id']]
            if d.name != name:
                raise MesonError('%s: uses crate %s as %s'
                                 % (j['name'], d.name, name))
            if d.id not in c.deps:
                c.deps.append(d.id)
    t = Target('rust', 'rust')
    left = sorted(made.values(), key=lambda c: c.id)
    while left:
        have = {c.id for c in t.crates}
        ready = [c for c in left if set(c.deps) <= have]
        if not ready:
            raise MesonError('crates that use each other: %s'
                             % ' '.join(c.id for c in left))
        t.crates += ready
        left = [c for c in left if c not in ready]
    t.kept = sorted({k for c in t.crates for k in c.kept})
    t.importgen = {f: importgen[f] for f in t.kept if f in importgen}
    t.upstream_targets = [j['name'] for j in js]
    return t


# Link arguments BSD make supplies its own way.
_LINKDROP = ('-shared', '-Wl,--start-group', '-Wl,--end-group')


def _md(d):
    """A system directory D, its compat subdirectory added when it is a
    library directory (@MLIB@, the emitter's ${MLIBDIR:D/${MLIBDIR}}): a
    compat build (MLIBDIR) links and runs with /usr/X11R7/lib/i386."""
    return d + '@MLIB@' if os.path.basename(d) == 'lib' else d


def _installed_md(v):
    """A macro's value of installed paths (':' between them), each under
    a library directory given its compat subdirectory there (_md):
    libgbm's backends, /usr/X11R7/lib/gbm, are /usr/X11R7/lib/i386/gbm
    for the compat build's libgbm."""
    out = []
    for p in v.split(':'):
        c = p.split('/')
        if p.startswith('/') and 'lib' in c:
            k = len(c) - 1 - c[::-1].index('lib')
            c[k] = _md('lib')
        out.append('/'.join(c))
    return ':'.join(out)


def _sysroot_arg(a, sysroot):
    """A link argument naming a directory in the sysroot, made the
    destdir's (-L, -rpath-link) or the installed system's (-rpath):
    [flags], [] to drop it (a directory searched anyway), or None for
    any other argument."""
    if sysroot is None:
        return None
    for opt in ('-L', '-Wl,-rpath-link,', '-Wl,-rpath,'):
        if a.startswith(opt):
            p = os.path.realpath(a[len(opt):])
            if not _under(p, sysroot):
                return None
            d = os.path.relpath(p, sysroot)
            if opt == '-Wl,-rpath,':
                return [opt + '/' + _md(d)]
            if d in SYSLIBDIRS:
                return []
            if opt == '-L':
                # What it finds there is found there at run time too.
                return [opt + '@D/' + _md(d), '-Wl,-rpath,/' + _md(d)]
            return [opt + '@D/' + _md(d)]
    return None


_LINKFILEOPTS = ('-Wl,--version-script', '-Wl,--dynamic-list')


def _linkfile(j, opt, f, builddir, srcroot):
    """opt (ending in ',' or '=') with its file f, a file of the sources
    (as @S/...); a file anywhere else is refused, not dropped."""
    p = os.path.normpath(os.path.join(builddir, f))
    if not _under(p, srcroot):
        raise MesonError('%s: %s names %s, not a file of the sources'
                         % (j['name'], opt.rstrip(',='), f))
    return opt + '@S/' + os.path.relpath(p, srcroot)


def _link(t, j, largs, builddir, srcroot, byfile, sysroot=None,
          external=()):
    libs, kinds, syslibs, ldflags, whole = [], {}, [], [], []
    inwhole, fileopt = False, None
    for a in largs:
        # The file of a link option given as two arguments
        # (-Wl,--version-script <file>), before anything else reads it.
        if fileopt:
            ldflags.append(_linkfile(j, fileopt + ',', a, builddir,
                                     srcroot))
            fileopt = None
            continue
        # Archives linked whole (meson's link_whole): libGL is only
        # these.
        if a in ('-Wl,--whole-archive', '-Wl,--no-whole-archive'):
            inwhole = a == '-Wl,--whole-archive'
            continue
        if a in _LINKDROP or a in PIC or a.startswith('-fuse-ld='):
            continue
        if a.startswith('-Wl,-soname,'):
            continue                    # bsd.lib.mk sets it
        if a.startswith(('-Wl,-rpath,', '-Wl,-rpath-link,')) and (
                '$ORIGIN' in a or builddir in a):
            continue
        sa = _sysroot_arg(a, sysroot)
        if sa is not None:
            ldflags += sa
            continue
        if a.startswith('-l'):
            syslibs.append(a[2:])
            continue
        f = os.path.realpath(os.path.join(builddir, a))
        if not a.startswith('-') and f in byfile:
            ln = _libname(f)
            if not ln:
                raise MesonError('%s: links %s' % (j['name'], a))
            libs.append(ln[0])
            if _rust(byfile[f]) and ln[0] not in t.rustlibs:
                t.rustlibs.append(ln[0])
            if inwhole:
                if ln[1] != 'a':
                    raise MesonError('%s: links %s whole' % (j['name'], a))
                whole.append(ln[0])
            if kinds.setdefault(ln[0], ln[1]) != ln[1]:
                raise MesonError('%s: links lib%s both static and shared'
                                 % (j['name'], ln[0]))
            continue
        if not a.startswith('-') and _under(f, sysroot):
            ln = _libname(f)
            if ln and ln[0] in external:
                libs.append(ln[0])
                kinds[ln[0]] = ln[1]
                continue
            if not ln or ln[1] != 'so':
                raise MesonError('%s: links %s from the sysroot (only '
                                 'shared libraries and external ones are '
                                 'handled)'
                                 % (j['name'], a))
            d = os.path.dirname(os.path.relpath(f, sysroot))
            if d not in SYSLIBDIRS:
                ldflags += ['-L@D/' + _md(d), '-Wl,-rpath,/' + _md(d)]
            syslibs.append(ln[0])
            continue
        # A file of the sources the link reads (libglvnd's symbol
        # versions), in the option or after it.
        if a in _LINKFILEOPTS:
            fileopt = a
            continue
        # ld takes its long options with one dash too (libva:
        # -Wl,-version-script,<file>).
        m = re.match(r'(-Wl,--?(?:version-script|dynamic-list)[,=])(.*)$', a)
        if m:
            ldflags.append(_linkfile(j, m.group(1), m.group(2), builddir,
                                     srcroot))
            continue
        if builddir in a or srcroot in a:
            raise MesonError('%s: link argument %s names the trees'
                             % (j['name'], a))
        ldflags.append(a)
    if fileopt:
        raise MesonError('%s: %s without its file' % (j['name'], fileopt))

    def squeeze(xs):
        return [x for i, x in enumerate(xs) if i == 0 or xs[i - 1] != x]
    t.libs, t.libkinds = squeeze(libs), kinds
    t.whole = list(dict.fromkeys(whole))
    t.syslibs = list(dict.fromkeys(syslibs))
    t.ldflags = list(dict.fromkeys(ldflags))
