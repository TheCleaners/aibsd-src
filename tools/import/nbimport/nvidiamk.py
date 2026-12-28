"""The build lists of NVIDIA's open kernel modules, from NVIDIA's own
makefiles.

import.conf describes each of our modules:

    [nvidia.modules.nvidia]
    srcs    = "../../../modules/nvidia/srcs.mk"   written here, relative
                                                  to the project
    list    = "kernel-open/nvidia/nvidia-sources.Kbuild"
                                  the sources of the interface to the
                                  kernel (NVIDIA_SOURCES += nvidia/nv.c)
    add     = ["..."]             sources Kbuild adds elsewhere, from
                                  the directory of the list's sources
    core    = "src/nvidia"        the part common to all systems: its
                                  Makefile is run (make -n) for a target
                                  like ours, and the compiler's command
                                  lines are read
    exports = "file"              a source whose EXPORT_SYMBOLs other
                                  modules use
    keep    = ["name", ...]       other names that stay global
    [nvidia.modules.nvidia.skip]  sources left out, with the reason
    "nv-dsi-parse-panel-props.c" = "Tegra"

srcs.mk sets, for sys/external/mit/nvidia-open/nvidia.mk:

    NVIDIA_OPEN                   the project's directory
    NV_VERSION                    from version.mk
    NV_OPEN_SRCS                  the interface to the kernel
    NV_CORE_SRCS                  the common part
    NV_CORE_CPPFLAGS              its -I, -D and -include
    NV_CORE_CFLAGS, _CSTD, _CXXSTD    what else changes the code
    NV_CORE_BLOBS                 files the core's Makefile compresses
                                  and embeds
    NV_KEEP                       global names, if others are hidden
    CPPFLAGS.<source>             flags of single sources
    .PATH                         the directories

A file replaced/<path under dist> is built in place of dist/<path>.
Upstream keeps copies of some files, one for each module; one replaced
file serves them all with

    [nvidia.replace]
    "nv-kthread-q.c" = "kernel-open/nvidia/nv-kthread-q.c"

make finds sources by name in .PATH: two files of one name, listed or
not, in directories searched for the same module are an error, except
for a replaced one, whose directory comes first.

make -n needs GNU make; no compiler is needed.
"""

import os
import re
import shlex
import shutil
import subprocess
import tempfile

ARCH = 'x86_64'
D = '${NVIDIA_OPEN}'

# A compiler that knows every flag NVIDIA's makefiles ask for, so that
# the lists do not depend on the machine they are made on.  It answers
# nv-compiler.sh, which preprocesses a few lines to see what it has; as
# an old GCC, for which the makefiles leave out -fcf-protection: the
# kernel does not use it.
FAKE_CC = '''#!/bin/sh
case " $* " in
*" -E "*)
	case $(cat) in
	*__GNUC_MINOR__*) echo 9 0 0 ;;
	*) echo gcc ;;
	esac ;;
esac
exit 0
'''


CC = 'NVIDIA_CC'


class NvidiaError(Exception):
    pass


def _version(project):
    with open(os.path.join(project.dist_dir, 'version.mk')) as f:
        m = re.search(r'^NVIDIA_VERSION\s*=\s*(\S+)', f.read(), re.M)
    if not m:
        raise NvidiaError('version.mk: no NVIDIA_VERSION')
    return m[1]


def _replaced(project, path):
    """The file, relative to the project, built for dist's PATH; or
    None."""
    same = project.conf['nvidia'].get('replace', {})
    r = os.path.join('replaced', same.get(os.path.basename(path), path))
    return r if os.path.exists(os.path.join(project.dir, r)) else None


def open_sources(project, conf):
    """Paths under dist of the kernel interface's sources."""
    path = conf['list']
    base = os.path.dirname(os.path.dirname(path))
    with open(os.path.join(project.dist_dir, path)) as f:
        text = re.sub(r'#.*', '', f.read())
    srcs = re.findall(r'_SOURCES\s*\+?=\s*(\S+\.c)\b', text)
    if not srcs:
        raise NvidiaError('%s: no sources' % path)
    d = os.path.dirname(srcs[0])
    srcs += [d + '/' + s for s in conf.get('add', [])]
    skip = dict(conf.get('skip', {}))
    out = []
    for s in srcs:
        if skip.pop(os.path.basename(s), None) is None:
            out.append(os.path.join(base, s))
    if skip:
        raise NvidiaError('%s: skipped but not listed: %s'
                          % (path, ' '.join(sorted(skip))))
    return out


class Core:
    """What a dry run of a core's Makefile compiles, and how."""

    def __init__(self, project, directory):
        self.dir = directory
        self.sources = []           # paths under dist
        self.cppflags = None        # common to all
        self.extra = {}             # path: further cppflags
        self.cflags = None
        self.std = {}               # '.c', '.cpp': flags of the language
        self.blobs = []             # (path under dist, embedded name)
        self._read(project)

    def _commands(self, project):
        gmake = os.environ.get('GMAKE') or shutil.which('gmake') or 'make'
        with tempfile.TemporaryDirectory() as tmp:
            cc = os.path.join(tmp, 'cc')
            with open(cc, 'w') as f:
                f.write(FAKE_CC)
            os.chmod(cc, 0o755)
            r = subprocess.run(
                [gmake, '-n', '-r', 'CC=' + cc, 'CXX=' + cc + ' -x-c++',
                 'LD=' + cc, 'OBJCOPY=' + cc, 'AR=' + cc, 'HOST_CC=' + cc,
                 'HOST_LD=' + cc, 'XZ=xz', 'TARGET_OS=FreeBSD',
                 'TARGET_ARCH=' + ARCH, 'NV_VERBOSE=1',
                 # Two tests write there, though it is a dry run.
                 'OUTPUTDIR=' + tmp, 'OUTPUTDIR_ABSOLUTE=' + tmp],
                cwd=os.path.join(project.dist_dir, self.dir),
                env={'PATH': os.environ['PATH'], 'LC_ALL': 'C'},
                capture_output=True, text=True)
        if r.returncode != 0:
            raise NvidiaError('make -n in %s: %s' % (self.dir, r.stderr))
        text = r.stdout.replace('\\\n', ' ').replace(tmp + '/cc', CC)
        text = text.replace(tmp, '/OUT')
        for line in text.split('\n'):
            yield line

    def _path(self, p):
        return os.path.normpath(os.path.join(self.dir, p))

    def _read(self, project):
        seen = {}
        for line in self._commands(project):
            m = re.match(r'xz\s.*?(\S+)\s*>\s*/OUT/(\S+)\.xz\s*$',
                         line.strip().replace('< ', ''))
            if m:
                self.blobs.append((self._path(m[1]), m[2]))
                continue
            if not line.startswith(CC + ' ') or ' -c ' not in line:
                continue
            argv = shlex.split(line.split(' && ')[0])[1:]
            src = argv[argv.index('-c') + 1]
            if src.startswith('/OUT'):
                continue            # the build's date and host
            seen[self._path(src)] = self._flags(argv, src)
        if not seen:
            raise NvidiaError('%s: no compiler command' % self.dir)
        self.sources = list(seen)
        # The common flags are the shortest list; the others add to it.
        cpps = {s: f[0] for s, f in seen.items()}
        self.cppflags = min(cpps.values(), key=len)
        for s, f in cpps.items():
            more = list(f)
            for x in self.cppflags:
                if x not in more:
                    raise NvidiaError('%s: compiled without %s' % (s, x))
                more.remove(x)
            if more:
                self.extra[s] = more
        self.cflags = self._same({s: f[1] for s, f in seen.items()})
        for ext in ('.c', '.cpp'):
            fs = {s: f[2] for s, f in seen.items() if s.endswith(ext)}
            if fs:
                self.std[ext] = self._same(fs)

    @staticmethod
    def _same(flags):
        first = next(iter(flags.values()))
        for s, f in flags.items():
            if f != first:
                raise NvidiaError('%s: other flags than the rest: %s'
                                  % (s, set(f) ^ set(first)))
        return first

    def _flags(self, argv, src):
        """(preprocessor, code, language) flags of a command line."""
        cpp, code, lang = [], [], []
        it = iter(argv)
        for a in it:
            if a in ('-c', '-o', '-MF', '-MT', '-include', '-I', '-D'):
                v = next(it)
                if a == '-I':
                    a, v = '-I' + D + '/' + self._dist(v), None
                elif a == '-D':
                    a, v = '-D' + v, None
                elif a == '-include':
                    a, v = '-include ' + D + '/' + self._dist(v), None
                else:
                    continue
            if a.startswith(('-I', '-D', '-include ')):
                if a not in cpp:
                    cpp.append(a)
            elif a.startswith(('-std=', '--std=')):
                lang.append('-' + a.lstrip('-'))
            elif a in ('-fno-operator-names', '-fno-rtti',
                       '-fno-exceptions', '-fcheck-new'):
                lang.append(a)
            elif a.startswith('-W') or a in ('-MMD', '-MP', '-x-c++'):
                pass
            elif a.startswith(('-f', '-m', '-O')):
                if a in code:
                    code.remove(a)
                # The last of -fx and -fno-x counts.
                neg = ('-f' + a[5:] if a.startswith('-fno-')
                       else '-fno-' + a[2:])
                if a.startswith('-f') and neg in code:
                    code.remove(neg)
                code.append(a)
            elif a != src:
                raise NvidiaError('%s: unknown compiler argument %s'
                                  % (src, a))
        return cpp, code, lang

    def _dist(self, p):
        return 'dist/' + self._path(p)


def _exports(project, path):
    with open(os.path.join(project.dist_dir, path)) as f:
        return sorted(set(re.findall(
            r'^(?:NV_)?EXPORT_SYMBOL(?:_GPL)?\((\w+)\)', f.read(), re.M)))


def _paths(project, name, sources):
    """The .PATH directories for SOURCES (paths under dist), those of
    replaced files first."""
    replaced = {}
    dirs = []
    for s in sources:
        r = _replaced(project, s)
        if r:
            d = os.path.dirname(r)
            replaced[os.path.basename(s)] = d
        else:
            d = os.path.dirname(os.path.join(project.dist, s))
        if d not in dirs:
            dirs.append(d)
    dirs.sort(key=lambda d: (not d.startswith('replaced'), d))
    want = {}
    for s in sources:
        b = os.path.basename(s)
        o = os.path.splitext(b)[0]
        if o in want:
            raise NvidiaError('%s: %s and %s make one object'
                              % (name, want[o], s))
        want[o] = s
    for s in sources:
        b = os.path.basename(s)
        found = [d for d in dirs
                 if os.path.exists(os.path.join(project.dir, d, b))]
        right = replaced.get(b, os.path.dirname(
            os.path.join(project.dist, s)))
        if found[0] != right or (b not in replaced and len(found) > 1):
            raise NvidiaError('%s: %s is in %s' % (name, b,
                                                   ' and '.join(found)))
    return dirs


def _quote(flag):
    """FLAG for a make variable that a shell command uses."""
    if re.search(r'["<>()\s]', flag) and not flag.startswith('-include '):
        return "'%s'" % flag
    return flag


def srcs_mk(project, name, conf, gen):
    out = ['# Generated by %s for %s; do not edit.' % (gen, name), '']
    sys = os.path.join(project.dir, os.path.dirname(conf['srcs']), '../..')
    out += ['NVIDIA_OPEN=\t${S}/%s' % os.path.relpath(project.dir, sys),
            'NV_VERSION=\t%s' % _version(project), '']
    srcs = open_sources(project, conf)
    core = Core(project, conf['core']) if 'core' in conf else None
    csrcs = core.sources if core else []
    for d in _paths(project, name, srcs + csrcs):
        out.append('.PATH:\t%s/%s' % (D, d))
    out.append('')
    out += ['NV_OPEN_SRCS+=\t' + os.path.basename(s) for s in srcs]
    for s in srcs:
        if _replaced(project, s):
            # Its quoted includes are beside the original.
            out.append('CPPFLAGS.%s+=\t-iquote %s/dist/%s'
                       % (os.path.basename(s), D, os.path.dirname(s)))
    if core:
        out += ['', 'NV_CORE_DIR=\t%s/dist/%s' % (D, core.dir)]
        out += ['NV_CORE_CPPFLAGS+=\t' + _quote(f) for f in core.cppflags]
        out += ['NV_CORE_CFLAGS+=\t' + f for f in core.cflags]
        for ext, var in (('.c', 'NV_CORE_CSTD'), ('.cpp', 'NV_CORE_CXXSTD')):
            if ext in core.std:
                out.append('%s=\t%s' % (var, ' '.join(core.std[ext])))
        out.append('')
        out += ['NV_CORE_SRCS+=\t' + os.path.basename(s) for s in csrcs]
        groups = []
        for s in csrcs:
            f = core.extra.get(s)
            if f is None:
                continue
            if f not in groups:
                groups.append(f)
                n = len(groups)
                out.append('')
                out += ['NV_CORE_CPPFLAGS%d+=\t%s' % (n, _quote(x))
                        for x in f]
            out.append('CPPFLAGS.%s+=\t${NV_CORE_CPPFLAGS%d}'
                       % (os.path.basename(s), groups.index(f) + 1))
        if core.blobs:
            out.append('')
            for path, blob in core.blobs:
                out.append('NV_CORE_BLOBS+=\t%s' % blob)
                out.append('NV_CORE_BLOB.%s=\t%s/dist/%s' % (blob, D, path))
    keep = list(conf.get('keep', []))
    if 'exports' in conf:
        keep += _exports(project, conf['exports'])
    if keep:
        out.append('')
        out += ['NV_KEEP+=\t' + k for k in keep]
    return '\n'.join(out) + '\n'


def outputs(project, gen):
    """{path: text} of every generated file."""
    mods = project.conf.get('nvidia', {}).get('modules', {})
    return {os.path.normpath(os.path.join(project.dir, c['srcs'])):
            srcs_mk(project, n, c, gen) for n, c in mods.items()}
