"""Kbuild reader: Linux kernel code, described from its own makefiles.

import.conf describes the drivers:

    [kbuild]
    sys = "../../.."            the kernel source tree (sys/), relative
                                to the project
    tree = "drm"                the Kbuild tree, relative to dist/
    kconfig = ["include/linux/kconfig_netbsd.h"]
                                Kconfig headers every driver reads first

    [kbuild.drivers.radeon]
    units = ["radeon:radeon-y"] each Kbuild directory (relative to the
                                tree) and the variable listing its objects
    kconfig = ["radeon/kconfig_radeon.h"]
                                the driver's own Kconfig headers
    flag = "radeon"             config(5) attribute and module [driver]
    rename_base = "radeon"      directory (relative to the tree) whose
                                relative path names a renamed source:
                                <flag>_<path with / and - as _>.c
                                [the first unit's directory]
    makeenv = {...}             extra variables for the evaluation
    flagmap = [["@FPU@", "${X}"]]  placeholder -> make text, in per-file
                                flags (the evaluation's makeenv can set
                                a placeholder where Linux has a flag)
    files = "radeon/files.radeon"  the config file whose generated part
                                this is, relative to the project
                                [<driver>/files.<driver>]
    srcs = "modules/radeon/srcs.mk"  the module's, relative to sys/
                                [modules/<flag>/srcs.mk]

Kernel code NetBSD keeps closer to its own build (the DRM core) uses
the "drm" style, and these as well:

    style = "drm"
    sort = true                 sources in path order, not upstream's
    extra = ["gpu/buddy.c"]     dist-relative sources listed first
    local = "drm"               project directory mirroring the tree
                                (the "driver" style takes it too, for
                                GPL-free fallbacks only):
                                <local>/<path> replaces the upstream
                                source (a wrapper if it #includes it),
                                <local>/<name>_nogpl.c is a GPL-free
                                fallback for a GPL-only one
    skip = { "x.c" = "why" }    tree-relative sources not built

Both styles take these:

    ifdef = { "x.c" = "CONFIG_X" }  tree-relative sources Kbuild builds
                                only with CONFIG_X, which the Kconfig
                                headers set on some architectures only:
                                the "driver" style builds them through a
                                wrapper that #includes them inside
                                #ifdef CONFIG_X; in the "drm" style the
                                local replacement does that itself.
                                A name can be a pattern ("x/*.c")
    arches = ["x86_64", "i386"] the architectures whose kernels build
                                from these lists [all of ARCHES]; where
                                Kbuild names other sources for one of
                                them than for x86_64, the difference
                                must be in ifdef (check_arches)

A unit's objects are expanded as Kbuild does: an object X.o with
X-y set stands for the objects of X-y (a composite object, a module),
and entries that are not objects (subdirectories) are dropped.

GNU make evaluates each unit directory's Kbuild (or Makefile) with
CONFIG_FOO=y for each option the Kconfig headers define as 1 for the
architecture, and CONFIG_FOO=n for a numeric value n, so the lists
follow Linux's own selection.  Per-file flags (CFLAGS_<object>) and the
directory's ccflags-y and subdir-ccflags-y come along, and so does
MAKEFILE_LIST: every makefile read, whose licenses go into the
description.

NetBSD's kernel build names objects by basename and a module build
finds sources by .PATH search, so a source gets a wrapper name when its
basename
  - repeats among the .c files of the built sources' directories
    (.PATH would take the wrong one), or
  - is already a file(5) of the kernel outside this driver's own
    files.<flag> (another DRM driver, or anything else), since a kernel
    may build both.
The names are stable: a rerun finds the other drivers' wrapper names,
not the clashing basenames.
"""

import fnmatch
import os
import re
import subprocess
import tempfile

from . import license
from .desc import BuildFile, Source, Target

ARCHDEFS = {
    'x86_64': ['-D__x86_64__', '-D_LP64'],
    'i386': ['-D__i386__'],
    'aarch64': ['-D__aarch64__', '-D_LP64'],
}

SRCTREE = '@SRCTREE@'


class KbuildError(Exception):
    pass


# The architectures the generated lists serve, x86_64's first: the lists
# are evaluated for it (generate.ARCH).
ARCHES = ('x86_64', 'i386', 'aarch64')


class Driver:
    """One driver's [kbuild.drivers.<name>] entry, with [kbuild]'s."""

    def __init__(self, project, name):
        kb = project.conf.get('kbuild')
        if not kb or name not in kb.get('drivers', {}):
            raise KbuildError('%s: no [kbuild.drivers.%s]'
                              % (project.conf_path, name))
        d = kb['drivers'][name]
        self.project = project
        self.name = name
        self.sys = os.path.normpath(os.path.join(project.dir,
                                                 kb.get('sys', '.')))
        self.tree = kb.get('tree', '.')
        self.tree_dir = os.path.join(project.dist_dir, self.tree)
        self.kconfig = list(kb.get('kconfig', [])) + list(d.get('kconfig', []))
        self.units = []
        for u in d['units']:
            directory, _, var = u.partition(':')
            if not var:
                raise KbuildError('%s: unit %s: no variable' % (name, u))
            self.units.append((directory, var))
        self.flag = d.get('flag', name)
        self.rename_base = d.get('rename_base', self.units[0][0])
        self.makeenv = {k: str(v) for k, v in d.get('makeenv', {}).items()}
        self.flagmap = [tuple(m) for m in d.get('flagmap', [])]
        self.style = d.get('style', 'driver')
        if self.style not in ('driver', 'drm'):
            raise KbuildError('%s: unknown style %s' % (name, self.style))
        self.files = os.path.join(project.dir,
                                  d.get('files', '%s/files.%s' % (name, name)))
        self.srcs = os.path.join(self.sys, d.get(
            'srcs', 'modules/%s/srcs.mk' % self.flag))
        self.sort = d.get('sort', False)
        self.extra = list(d.get('extra', []))
        self.local = d.get('local')
        self.skip = dict(d.get('skip', {}))
        self.ifdef = dict(d.get('ifdef', {}))
        self.arches = list(d.get('arches', ARCHES))
        for a in self.arches:
            if a not in ARCHES:
                raise KbuildError('%s: unknown architecture %s' % (name, a))
        # The lists are x86_64's; the others are checked against it.
        if self.arches[:1] != ['x86_64']:
            raise KbuildError('%s: arches must start with x86_64' % name)

    def ifdef_of(self, src):
        """The Kconfig symbol source SRC is built only with, or ''."""
        if src in self.ifdef:
            return self.ifdef[src]
        for pat, sym in self.ifdef.items():
            if fnmatch.fnmatchcase(src, pat):
                return sym
        return ''

    def mapflag(self, f):
        """Flag F with the placeholders mapped (empty if it maps away)."""
        for old, new in self.flagmap:
            f = f.replace(old, new)
        return f.strip()


def normpath(path):
    """Drop . and empty parts and resolve .. against what precedes it;
    a leading .. stays."""
    parts = []
    for p in path.split('/'):
        if p in ('', '.'):
            continue
        if p == '..' and parts and parts[-1] != '..':
            parts.pop()
            continue
        parts.append(p)
    return '/'.join(parts)


def kconfig_vars(drv, arch, cc='cc'):
    """CONFIG_FOO=y for each option the Kconfig headers define as 1,
    CONFIG_FOO=n for other numbers, as make variables."""
    if arch not in ARCHDEFS:
        raise KbuildError('unknown architecture %s' % arch)
    text = b''
    for h in drv.kconfig:
        with open(os.path.join(drv.project.dir, h), 'rb') as f:
            text += f.read()
    out = subprocess.run([cc, '-E', '-dM', '-undef'] + ARCHDEFS[arch]
                         + ['-x', 'c', '-'], input=text, check=True,
                         stdout=subprocess.PIPE).stdout.decode()
    v = {}
    for line in out.splitlines():
        m = re.fullmatch(r'#define (CONFIG_[A-Za-z0-9_]*) ([0-9]+)', line)
        if m:
            v[m[1]] = 'y' if m[2] == '1' else m[2]
    return v


class Evaluator:
    """Runs GNU make on a unit directory's Kbuild file."""

    def __init__(self, drv, arch, gmake=None, cc=None):
        self.drv = drv
        self.gmake = gmake or os.environ.get('GMAKE') or 'gmake'
        if subprocess.run(['sh', '-c', 'command -v "$0"', self.gmake],
                          stdout=subprocess.DEVNULL).returncode:
            self.gmake = 'make'
        # make copies the program on stdin into TMPDIR; _objects() knows
        # it there.
        self.env = {'PATH': os.environ.get('PATH', '/usr/bin:/bin'),
                    'ARCH': arch, 'TMPDIR': tempfile.gettempdir()}
        self.env.update(kconfig_vars(drv, arch,
                                     cc or os.environ.get('CC') or 'cc'))
        self.env.update(drv.makeenv)

    def lines(self, unit, text):
        """Lines that make text TEXT ($(info ...) calls) prints, with
        unit's Kbuild file included first."""
        d = os.path.join(self.drv.tree_dir, unit)
        mk = 'Kbuild' if os.path.isfile(os.path.join(d, 'Kbuild')) \
            else 'Makefile'
        prog = 'include %s\n%s\n__nbimport:\n\t@:\n' % (mk, text)
        r = subprocess.run([self.gmake, '-s', '-f', '-', '__nbimport',
                            'src=.', 'srctree=' + SRCTREE],
                           input=prog.encode(), cwd=d, env=self.env,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if r.returncode:
            raise KbuildError('%s: make failed:\n%s'
                              % (d, r.stderr.decode()))
        return r.stdout.decode().splitlines()


def _objects(ev, drv, warn):
    """(dir/object, per-file flags, makefiles read) per unit object, and
    {dir/object: flags CFLAGS_REMOVE_<object> takes away}.  The removed
    flags are taken out of the object's own flags here."""
    seen, objs, mfiles, removed = set(), [], [], {}
    tmp = os.path.realpath(tempfile.gettempdir()) + '/'
    for unit, var in drv.units:
        out = ev.lines(unit, '$(foreach c,$(filter %%.o,$(%s)),'
                       '$(foreach o,$(or $($(c:.o=-y)),$(c)),'
                       '$(info O|$(o)|$(CFLAGS_$(o)))'
                       '$(info R|$(o)|$(CFLAGS_REMOVE_$(o)))))'
                       '$(foreach c,$(filter-out %%.o %%/,$(%s)),'
                       '$(info X|$(c)))'
                       '$(info M|$(MAKEFILE_LIST))' % (var, var))
        for line in out:
            kind, _, rest = line.partition('|')
            if kind == 'O':
                o, _, fl = rest.partition('|')
                path = normpath(unit + '/' + o)
                if not o.endswith('.o'):
                    raise KbuildError('%s: %s in %s is not an object'
                                      % (unit, o, var))
                if path.split('/', 1)[0] == '..':
                    raise KbuildError('%s: object %s is outside the tree'
                                      % (unit, o))
                if '"' in fl or '\\' in fl:
                    raise KbuildError('%s: flags of %s have quotes or '
                                      'backslashes: %s' % (unit, o, fl))
                if path not in seen:            # Kbuild lists each once
                    seen.add(path)
                    objs.append((path, fl))
            elif kind == 'R':
                o, _, fl = rest.partition('|')
                if fl.split():
                    removed[normpath(unit + '/' + o)] = set(fl.split())
            elif kind == 'X':
                warn('%s: %s in %s is not an object; skipped'
                     % (unit, rest, var))
            elif kind == 'M':
                for m in rest.split():
                    if m == '-' or (m.startswith('/') and
                                    os.path.realpath(m).startswith(tmp)):
                        continue        # the program on stdin
                    if m.startswith('/'):
                        warn('%s: makefile %s is outside the tree; its '
                             'license is not recorded' % (unit, m))
                        continue
                    mfiles.append(normpath(unit + '/' + m))
    objs = [(o, ' '.join(f for f in fl.split()
                         if f not in removed.get(o, ())) if o in removed else fl)
            for o, fl in objs]
    return objs, mfiles, removed


def _dirflags(ev, drv, warn):
    """Directory-wide flags; -I directories relative to the tree."""
    seen, flags = set(), []
    for unit, _ in drv.units:
        words, rm = [], []
        for line in ev.lines(unit, '$(info F|$(ccflags-y) $(subdir-ccflags-y))'
                             '$(info R|$(ccflags-remove-y))'):
            kind, _, rest = line.partition('|')
            (words if kind == 'F' else rm if kind == 'R' else []).extend(
                rest.split())
        rm = [f for f in rm if drv.mapflag(f)]
        if rm:
            warn('%s: ccflags-remove-y ignored: %s' % (unit, ' '.join(rm)))
        i = 0
        while i < len(words):
            f = words[i]
            if f == '-I' and i + 1 < len(words):
                f = '-I' + words[i + 1]
                i += 1
            i += 1
            top = '-I' + SRCTREE + '/drivers/gpu/drm/'
            if f.startswith(top):
                f = '-I@T/' + normpath(f[len(top):])
            elif f.startswith('-I' + SRCTREE + '/') or f.startswith('-I/'):
                warn('skipping %s' % f)
                continue
            elif f.startswith('-I'):
                f = '-I@T/' + normpath(unit + '/' + f[2:])
            if f not in seen:
                seen.add(f)
                flags.append(f)
    return flags


def kernel_basenames(drv):
    """Basenames (without .c) of the kernel's file(5) sources outside
    this driver's own files.<driver>."""
    own = os.path.realpath(drv.files)
    names = set()
    for root, _, files in os.walk(drv.sys):
        for fn in files:
            if fn != 'files' and not fn.startswith('files.'):
                continue
            path = os.path.join(root, fn)
            if os.path.realpath(path) == own:
                continue
            with open(path, 'rb') as f:
                for line in f:
                    m = re.match(rb'file[ \t\v\f\r]+(\S+)', line)
                    if m:
                        b = m[1].decode('latin-1').rsplit('/', 1)[-1]
                        if b.endswith('.c'):
                            names.add(b[:-2])
    return names


def read(project, name, arch='x86_64', warn=None, gmake=None, cc=None):
    """The Target for driver NAME of PROJECT on ARCH."""
    import sys
    warn = warn or (lambda m: print('kbuild: %s' % m, file=sys.stderr))
    drv = Driver(project, name)
    ev = Evaluator(drv, arch, gmake=gmake, cc=cc)
    objs, mfiles, removed = _objects(ev, drv, warn)
    t = Target('kmod', drv.flag, drv.style)
    cl = license.Classifier(project.permissive)
    if drv.style == 'drm':
        _drm_sources(project, drv, objs, t, cl, warn)
    else:
        _driver_sources(drv, objs, t, cl)
    names = [s.name for s in t.sources if not s.skip]
    rep = sorted({n for n in names if names.count(n) > 1})
    if rep:
        raise KbuildError('built names repeat: %s' % ' '.join(rep))
    t.cflags = [('-I' + drv.tree + '/' + f[len('-I@T/'):])
                if f.startswith('-I@T/') else f
                for f in _dirflags(ev, drv, warn)]
    # Per-file options cannot take back a directory-wide flag.
    for o, fl in removed.items():
        left = sorted(f for f in fl if f in t.cflags)
        if left:
            warn('%s: CFLAGS_REMOVE takes away directory-wide %s; ignored'
                 % (o, ' '.join(left)))
    for m in dict.fromkeys(mfiles):
        with open(os.path.join(drv.tree_dir, m), 'rb') as f:
            lic = license.license_of(f.read())
        t.buildfiles.append(BuildFile(drv.tree + '/' + m, lic,
                                      cl.classify(lic)))
    return drv, t


def _license(cl, path):
    with open(path, 'rb') as f:
        lic = license.license_of(f.read())
    return lic, cl.classify(lic)


def _driver_sources(drv, objs, t, cl):

    # Basenames that repeat among the .c files of the built sources'
    # directories, or that the kernel already has elsewhere.
    count = {}
    for d in sorted({o.rsplit('/', 1)[0] for o, _ in objs}):
        try:
            entries = os.listdir(os.path.join(drv.tree_dir, d))
        except FileNotFoundError:
            entries = []
        for e in entries:
            if e.endswith('.c'):
                count[e[:-2]] = count.get(e[:-2], 0) + 1
    dups = {b for b, n in count.items() if n > 1}
    built = {o.rsplit('/', 1)[-1][:-2] for o, _ in objs}
    dups |= built & kernel_basenames(drv)

    for o, fl in objs:
        src = o[:-2] + '.c'
        base = src.rsplit('/', 1)[-1]
        if base[:-2] in dups:
            rel = src[:-2]
            if rel.startswith(drv.rename_base + '/'):
                rel = rel[len(drv.rename_base) + 1:]
            nm = '%s_%s.c' % (drv.flag, rel.replace('/', '_').replace('-', '_'))
        else:
            nm = base
        if not os.path.isfile(os.path.join(drv.tree_dir, src)):
            raise KbuildError('%s: no source %s (an assembler or generated '
                              'source needs support here)' % (drv.name, src))
        lic, cls = _license(cl, os.path.join(drv.tree_dir, src))
        s = Source(drv.tree + '/' + src, nm, fl, lic, cls,
                   ifdef=drv.ifdef_of(src))
        # A GPL-free fallback for a GPL-only source: <local>/<src>
        # with _nogpl before .c, the local directory mirroring the tree.
        if drv.local is not None and not s.permissive:
            fb = os.path.join(drv.project.dir, drv.local,
                              src[:-2] + '_nogpl.c')
            if os.path.isfile(fb):
                s.fallback = os.path.relpath(fb, drv.project.dir)
        t.sources.append(s)


def _drm_sources(project, drv, objs, t, cl, warn):
    """Sources the "drm" way: NetBSD replacements, wrappers and GPL-free
    fallbacks from the local directory, the skip list, no renaming."""
    for o, fl in objs:
        if fl.strip():
            warn('%s: per-file flags not carried by the drm style: %s'
                 % (o, fl.strip()))
    for e in drv.extra:
        lic, cls = _license(cl, os.path.join(project.dist_dir, e))
        t.sources.append(Source(e, e.rsplit('/', 1)[-1], '', lic, cls))
    paths = [o[:-2] + '.c' for o, _ in objs]
    if drv.sort:
        paths = sorted(set(paths))
    loc = os.path.join(project.dir, drv.local or drv.tree)
    for p in paths:
        s = Source(drv.tree + '/' + p, p.rsplit('/', 1)[-1])
        up = os.path.join(drv.tree_dir, p)
        mine = os.path.join(loc, p)
        fallback = mine[:-2] + '_nogpl.c'
        if os.path.isfile(up):
            s.license, s.cls = _license(cl, up)
        if p in drv.skip:
            s.skip = drv.skip[p]
        elif not os.path.isfile(up) and not os.path.isfile(mine):
            s.skip, s.missing = 'XXX no such source', True
        elif (os.path.isfile(fallback) and os.path.isfile(up)
              and not s.permissive):
            s.fallback = os.path.relpath(fallback, project.dir)
        elif os.path.isfile(mine):
            s.replacement = os.path.relpath(mine, project.dir)
            inc = '#include "../%s/%s/%s"' % (project.dist, drv.tree, p)
            with open(mine) as f:
                lines = [line.rstrip('\n') for line in f]
            s.wrapper = inc in lines
        if drv.ifdef_of(p):
            s.ifdef = drv.ifdef_of(p)
            if not s.replacement or '#ifdef ' + s.ifdef not in lines:
                raise KbuildError('%s: %s is built only with %s: its local '
                                  'replacement must test it (#ifdef %s)'
                                  % (drv.name, p, s.ifdef, s.ifdef))
        t.sources.append(s)


def check_arches(project, name, warn=None):
    """Driver NAME's sources for each of its architectures, against
    x86_64's: a source Kbuild names for some of them only must be in the
    driver's ifdef (and is then built everywhere, empty where its symbol
    is not set).  Returns the problems, as lines."""
    drv = Driver(project, name)
    lists = {}
    for a in drv.arches:
        _, t = read(project, name, a, warn=warn)
        lists[a] = {s.path.split('/', 1)[1] for s in t.sources}
    base = lists[drv.arches[0]]
    bad = []
    for a in drv.arches[1:]:
        for p in sorted(base ^ lists[a]):
            if not drv.ifdef_of(p):
                yes, no = ((a, drv.arches[0]) if p in lists[a]
                           else (drv.arches[0], a))
                bad.append('%s: %s is built on %s but not on %s: list it '
                           'in ifdef (or leave %s out of arches)'
                           % (name, p, yes, no, a))
    return bad
