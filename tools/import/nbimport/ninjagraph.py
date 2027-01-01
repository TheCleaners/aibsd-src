"""What CMake's and meson's readers share: ninja's graph and logs.

Both generators leave a build.ninja whose graph tells what made each
build-tree file (-t query), what a link takes in which order, what a
custom command runs (-t commands), and, after a build, what each
compile and command read (-t deps).  This module reads those, marks
paths (@S/ in the source tree, @B/ in the build tree), and groups a
target's per-source flags into named sets (common_flags(),
add_sources()).
"""

import fnmatch
import os
import re
import shlex
import subprocess

from .desc import Rule


class ReadError(Exception):
    pass


# Flags that only decorate output.  -fPIC stays: a static-only
# library may want it (compiler-rt's builtins end up in shared
# objects); _merge drops it from a shared build BSD make makes PIC.
DROP = {'-fdiagnostics-color', '-fcolor-diagnostics'}


PIC = ('-fPIC', '-fpic')


DROP_PAIRS = {('-Xclang', '-fno-pch-timestamp')}


def _ninja(builddir, *args):
    r = subprocess.run(['ninja', '-C', builddir] + list(args),
                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                       text=True)
    return r.stdout if r.returncode == 0 else ''


def resolve(p, builddir):
    """P with the links of vendor's upstream layouts resolved
    (BUILDDIR/.monorepo for CMake, BUILDDIR.src for meson with Rust
    crates): what comes through them is upstream source, not the
    build's.  A directory of links (vendor makes those above the
    configured one) stands for the one its entries are in."""
    for mono in (os.path.join(builddir, '.monorepo') + '/',
                 builddir + '.src/'):
        if (p + '/').startswith(mono):
            break
    else:
        return p
    p = os.path.realpath(p)
    if (p + '/').startswith(mono) and os.path.isdir(p):
        # Most of them: a patched file's leads elsewhere.
        dirs = [os.path.dirname(os.path.realpath(os.path.join(p, e)))
                for e in sorted(os.listdir(p))
                if os.path.islink(os.path.join(p, e))]
        if dirs:
            return max(dirs, key=dirs.count)
    return p


def tree_top(d):
    """The top of the NetBSD source tree holding directory D, or None."""
    while not os.path.exists(os.path.join(d, 'build.sh')):
        if os.path.dirname(d) == d:
            return None
        d = os.path.dirname(d)
    return d


def _mark(p, builddir, srcroot):
    """An absolute path as @S/ or @B/, else unchanged."""
    p = resolve(p, builddir)
    if p.startswith(builddir + '/'):
        return '@B/' + os.path.relpath(p, builddir)
    if p.startswith(srcroot + '/'):
        return '@S/' + os.path.relpath(p, srcroot)
    return p


class ImportGen(ReadError):
    """REL is made by a CMake or Python script, which build.sh cannot
    run, so its output is made at import time and kept."""

    def __init__(self, rel, command):
        super().__init__('%s: made by %s' % (rel, command))
        self.rel, self.command = rel, command


def _cmake_script(run):
    """The interpreter, if the command RUN is a script build.sh cannot
    run: a CMake script (cmake -P) or a Python one (clang's
    bundle_resources.py); its output is made at import time and kept."""
    name = os.path.basename(run[0])
    if name == 'cmake' and '-P' in run:
        return 'cmake'
    if re.fullmatch(r'python(3(\.[0-9]+)?)?', name):
        return 'python3'
    return None


def _is_copy(run):
    """Whether the command RUN is cmake's copy of one file."""
    return (len(run) == 5 and os.path.basename(run[0]) == 'cmake'
            and run[1] == '-E' and run[2] in ('copy', 'copy_if_different'))


def _made_at_import(builddir, rel):
    cmd = _ninja(builddir, '-t', 'commands', '-s', rel).strip()
    if not cmd or '\n' in cmd:
        return False
    return any(_cmake_script(shlex.split(c)) for c in cmd.split(' && ')
               if c.strip())


def _rule(builddir, srcroot, rel, tools):
    """The Rule that makes REL (build-tree relative), its tool a
    program of the build: TOOLS maps program paths to target names."""
    cmd = _ninja(builddir, '-t', 'commands', '-s', rel).strip()
    if not cmd or '\n' in cmd:
        raise ReadError('%s: no single command makes it' % rel)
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
            raise ReadError('%s: command does more than one thing: %s'
                             % (rel, cmd))
    tool = tools.get(os.path.normpath(os.path.join(cwd, run[0])))
    interp = _cmake_script(run) if tool is None else None
    if interp:
        def mark(a):
            for root, m in ((builddir, '@B'), (srcroot, '@S')):
                a = a.replace(root + '/', m + '/').replace(root, m)
            return a
        # The interpreter by its name: its path is the configuring
        # machine's.
        words = [interp] + [mark(a) for a in run[1:]]
        if cwd != builddir:
            words = ['cd', mark(cwd), '&&'] + words
        raise ImportGen(rel, ' '.join(words))
    if tool is None and _is_copy(run):
        src, dst = (os.path.normpath(os.path.join(cwd, p)) for p in run[3:])
        if (dst == os.path.join(builddir, rel)
                and src.startswith(builddir + '/')):
            # Made under another name and copied (liboffload's headers):
            # make it under its own.
            r = _rule(builddir, srcroot, os.path.relpath(src, builddir), tools)
            cwd = os.path.normpath(os.path.join(builddir, r.cwd))
            r.args = [os.path.relpath(dst, cwd)
                      if os.path.normpath(os.path.join(cwd, a)) == src else a
                      for a in r.args]
            r.outputs = [rel]
            return r
    if tool is None:
        raise ReadError('%s: made by %s, not a program of the build'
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
            raise ReadError('%s: reads %s, outside the trees' % (rel, i))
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
                raise ReadError('%s: %s %s: a build-tree directory as a '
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
            raise ReadError('%s: argument %s names a path outside the '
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

    def __init__(self, builddir, srcroot, warn, owner=r'CMakeFiles/([^/]+)\.dir/'):
        self.warn = warn
        self.unknown = set()
        self.builddir = builddir
        self.srcroot = srcroot
        self.cache = {}
        self.reads = None              # {target: {build-tree file}}
        # Files a command makes that build.sh cannot run (a Python
        # generator): made at import time and kept, like configured
        # files.
        self.importtime = set()
        self.made = ()                 # import.conf's made
        r = subprocess.run(['ninja', '-C', builddir, '-t', 'deps'],
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                           text=True)
        cur = None
        for line in r.stdout.splitlines():
            if line and not line[0].isspace():
                m = re.search(owner, line)
                cur = m[1] if m else None
                if cur is not None:
                    if self.reads is None:
                        self.reads = {}
                    self.reads.setdefault(cur, set())   # perhaps none
            elif cur is not None and line.strip():
                f = resolve(os.path.normpath(
                    os.path.join(builddir, line.strip())), builddir)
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
        if path in self.importtime:
            return ('configured', None)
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
            src = [i for i in (resolve(i, self.builddir) for i in inputs)
                   if os.path.isabs(i) and i.startswith(self.srcroot + '/')]
            res = ('built', None)
            if _made_at_import(self.builddir, rel) and \
                    not is_made(rel, self.made):
                res = ('configured', None)
            elif len(src) == 1 and os.path.isfile(path) and \
                    _same(path, src[0]):
                res = ('copy', src[0])
        self.cache[path] = res
        return res


def _same(a, b):
    with open(a, 'rb') as f, open(b, 'rb') as g:
        return f.read() == g.read()


# CMake's bookkeeping in a build-tree directory, never read by a compile.
_BOOKKEEPING = re.compile(r'(^|/)(CMakeFiles/|cmake_install\.cmake$|meson-'
                          r'(private|info|logs|uninstalled)/|[^/]*\.p/|'
                          r'build\.ninja$|compile_commands\.json$|\.ninja_)'
                          r'|\.d$')


def _includes(paths, copies, kept, built, target, warn, sysroot=None):
    """Include directories, build-tree ones replaced: -I@K/<dir> for its
    configured files, then the source directories its copies come
    from.  -I@T/<dir>: another import's, from the top of the tree;
    -I@D/<dir>: one of SYSROOT's, the destdir's."""
    out = []
    b, s = copies.builddir, copies.srcroot
    top = tree_top(s)
    for p, system in paths:
        opt = '-isystem' if system else '-I'
        q = os.path.normpath(p)
        if sysroot and q.startswith(sysroot + '/'):
            out.append(opt + '@D/' + os.path.relpath(q, sysroot))
            continue
        p = resolve(q, b)
        if p.startswith(s + '/') or p == s:
            out.append(opt + os.path.relpath(p, s))
            continue
        if p != q and top and p.startswith(top + '/'):
            # Another import's, through the monorepo links.
            out.append(opt + '@T/' + os.path.relpath(p, top))
            continue
        if not (p == b or p.startswith(b + '/')):
            warn('include directory %s is outside the source and build '
                 'trees; dropped' % p)
            continue
        rel = os.path.relpath(p, b)
        roots, conf, made = [], False, False
        for root, _, files in os.walk(p):
            for fn in sorted(files):
                f = os.path.join(root, fn)
                r = os.path.relpath(f, b)
                # Only what this target's compiles read (the deps log):
                # the build root holds every target's files.
                if _BOOKKEEPING.search(r) or not copies.used(target, r):
                    continue
                kind, src = copies.origin(f)
                inner = os.path.relpath(f, p)
                if kind == 'copy':
                    if not src.endswith('/' + inner):
                        raise ReadError('%s: copied from %s under another '
                                         'name' % (f, src))
                    r = os.path.relpath(src[:-len(inner) - 1], s)
                    if r not in roots:
                        roots.append(r)
                else:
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


def _libname(on_disk):
    """'libc++.so.1.0' -> ('c++', '1', '0'); 'libunwind.a' -> ...."""
    m = re.fullmatch(r'lib(.+?)\.(a|so)((?:\.\d+)*)', os.path.basename(on_disk))
    if not m:
        return None
    ver = m[3].lstrip('.').split('.') if m[3] else []
    return m[1], m[2], ver


def _extra(base, fl):
    """FL's flags beyond BASE, if FL is BASE with flags added."""
    i, extra = 0, []
    for f in fl:
        if i < len(base) and f == base[i]:
            i += 1
        else:
            extra.append(f)
    return extra if i == len(base) else None


def _check_paths(ts, *roots):
    """Generated Makefiles are committed: no flag may hold the paths
    of the machine that configured the build."""
    for t in ts.values():
        flags = [f for v in t.langflags.values() for f in v]
        flags += [f for s in t.sources for f in s.flags] + t.ldflags
        flags += [a for r in t.rules for a in r.args]
        flags += list(getattr(t, 'importgen', {}).values())
        flags += [f for c in t.crates for f in c.flags + [c.root]]
        for f in flags:
            for r in roots:
                if r in f:
                    raise ReadError('lib%s: flag %s holds the path %s'
                                     % (t.name, f, r) if t.kind == 'lib'
                                     else '%s: flag %s holds the path %s'
                                     % (t.name, f, r))


_LINKTOO = ('-pthread', '-flto', '-fno-lto', '-fsanitize', '-fno-sanitize',
            '-fprofile', '-fcoverage', '-fopenmp', '-fxray', '-m32', '-m64',
            '-mx32', '-mabi=', '--target=', '-static', '-nostdlib', '-nodefaultlibs', '-stdlib',
            '-rtlib', '--rtlib', '-unwindlib', '--unwindlib', '--sysroot',
            '-fuse-ld', '-shared-libgcc', '-static-libgcc')


def rule_for(builddir, srcroot, f, tools, rules):
    """The Rule making build-tree file F, from RULES ({file: Rule}) or
    read; a command making several files is one Rule with all its
    outputs (several rules would each run it, at once under -j)."""
    if f in rules:
        return rules[f]
    new = _rule(builddir, srcroot, f, tools)
    same = [x for x in rules.values() if (x.tool, x.cwd, x.args)
            == (new.tool, new.cwd, new.args)]
    r = same[0] if same else new
    if same:
        r.outputs.append(f)
        r.inputs = list(dict.fromkeys(r.inputs + [
            i for i in new.inputs if i != '@B/' + r.outputs[0]]))
    rules[f] = r
    return r


def is_made(rel, made):
    """Whether build-tree file REL is one import.conf's made names, whose
    rule is the Makefile.inc's."""
    return any(fnmatch.fnmatchcase(rel, m) for m in made)


def rules_of(t, builddir, srcroot, tools, rules, made=()):
    """T's rules, following built inputs of rules (added to T.built);
    returns the tools they run.  Files MADE by hand-written rules have
    none here."""
    need, todo, more = [], list(t.built), set()
    while todo:
        rel = todo.pop()
        if is_made(rel, made):
            t.made = sorted(set(t.made) | {rel})
            continue
        try:
            r = rule_for(builddir, srcroot, rel, tools, rules)
        except ImportGen as g:
            # Kept, as configured files are; the command is recorded.
            t.built.remove(rel)
            t.kept = sorted(set(t.kept) | {rel})
            t.importgen[rel] = g.command
            continue
        if r not in need:
            need.append(r)
            more.add(r.tool)
            new = [i[3:] for i in r.inputs if i.startswith('@B/')
                   and i[3:] not in t.built]
            todo += new
            t.built += new
    t.rules = need
    return more


def common_flags(srcs):
    """{language: flags}: per language, the flags most of SRCS
    ([(Source, language, flags)]) share."""
    lf, count = {}, {}
    for src, lang, fl in srcs:
        k = (lang, tuple(fl))
        count[k] = count.get(k, 0) + 1
    for (lang, fl), c in sorted(count.items(), key=lambda x: -x[1]):
        lf.setdefault(lang, list(fl))
    return lf


def add_sources(t, srcs, lf):
    """SRCS into T: each source's group is its language's set when its
    flags are that set with flags added (Source.flags), else a set of
    its own (C_2, ...)."""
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


def set_version(t, ver, what):
    """T's shared-library version from VER (['2', '134', '0'])."""
    if not ver:
        raise ReadError('%s: shared library with no version' % what)
    if len(ver) > 3:
        raise ReadError('%s: version %s has more than three parts'
                        % (what, '.'.join(ver)))
    t.shlib_major = ver[0]
    t.shlib_minor = ver[1] if len(ver) > 1 else ''
    t.shlib_teeny = ver[2] if len(ver) > 2 else ''


def link_only(t):
    """Drop link flags that only repeat compile flags, unless the
    driver needs them to link too: BSD make's link line does not carry
    COPTS."""
    comp = {f for fl in t.langflags.values() for f in fl}
    t.ldflags = [f for f in t.ldflags
                 if f not in comp or f.startswith(_LINKTOO)]


def link_objects(builddir, art):
    """The objects ninja's link edge for ART takes, in order."""
    objs = []
    for line in _ninja(builddir, '-t', 'query', art).splitlines()[2:]:
        st = line.strip()
        if st == 'outputs:' or st.startswith('|'):
            break
        if st.endswith('.o'):
            objs.append(st)
    return objs

