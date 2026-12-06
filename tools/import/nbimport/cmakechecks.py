"""Host checks of a CMake configuration, made probes the build runs.

A tool built for the build host (vendor cmake -H) includes headers
CMake configured from its checks: does the host have mallinfo(), is
pthread_create in -lpthread.  Those answers are the import host's; a
build on another host (NetBSD, macOS, another Linux) needs its own.
So the checks behind a configured header become probes: the check's
own program, compiled with the host's compiler when the tools are
built, as configure does for the other tools.

CMake records each check in CMakeFiles/CMakeConfigureLog.yaml: its
variable, result and commands; configured with --debug-trycompile it
also keeps each check's program.  read() takes them from there.

A configured header is kept as a template (template()): each line
that depends on a check carries both its forms,

    @?HAVE_MALLINFO@#define HAVE_MALLINFO 1@/* #undef HAVE_MALLINFO */

and a value set at build time (the default target triple from
MACHINE_GNU_PLATFORM) appears as @{NAME}.  The configuration
directory's Makefile (config_makefile()) runs the probes, writes their
results to probes.mk (VAR=0 or 1, which the other Makefiles include,
for the system libraries a check found: -ldl, -lrt), and makes each
header from its template.

A configured value that is no check's own result is either named in
the project's configuration -- `follows' (HAVE_BACKTRACE follows the
check _Backtrace_SYM_FOUND) or `values' (set at build time) -- or kept
as the import host had it: constants of the configuration (versions,
options), and what CMake decides from the platform rather than a
check, which is the same on every Unix host the tools build on.
"""

import dataclasses
import os
import re
import shlex
from dataclasses import dataclass, field

LOG = 'CMakeFiles/CMakeConfigureLog.yaml'


class CheckError(Exception):
    pass


@dataclass
class Check:
    var: str
    ok: bool
    lang: str                       # 'C' or 'CXX'
    source: str                     # the check's program (None: gone)
    suffix: str                     # .c, .cxx
    flags: list = field(default_factory=list)   # -D, -U, -I, -std=
    libs: list = field(default_factory=list)    # -l<name>

    def lib(self):
        """The library this check looks in, if it is one such check
        (`Looking for pthread_create in pthread'): -l<name> alone."""
        own = [x for x in self.libs if x != '-lm']
        return own[0][2:] if len(own) == 1 else None


def _events(builddir):
    import yaml                     # import time only
    path = os.path.join(builddir, LOG)
    try:
        with open(path) as f:
            docs = list(yaml.safe_load_all(f))
    except FileNotFoundError:
        raise CheckError('%s: no configure log (CMake 3.26 or later)' % path)
    return [e for d in docs if d for e in d.get('events', [])]


def _command(stdout, marker):
    """The tokens of the build command in a check's output whose line
    holds MARKER ('-c ' for the compile, '-o cmTC_' for the link)."""
    for line in stdout.splitlines():
        if marker in line and ('/' in line or '\\' in line):
            line = re.sub(r'^\s*\[\d+/\d+\]\s*', '', line)
            line = line.replace(': && ', '').rstrip(' &:')
            return shlex.split(line)
    return []


def read(builddir):
    """{variable: Check} of the configuration in BUILDDIR, the last
    result of each (a reconfigure appends to the log)."""
    checks = {}
    for e in _events(builddir):
        if e.get('kind') != 'try_compile-v1':
            continue
        br = e.get('buildResult', {})
        var = br.get('variable')
        if not var:
            continue
        src = e['directories']['source']
        progs = [f for f in sorted(os.listdir(src))
                 if f.endswith(('.c', '.cxx', '.cpp', '.cc'))] \
            if os.path.isdir(src) else []
        if len(progs) != 1:
            # CMake's own compiler and ABI tests have none; a check's
            # program is gone when CMake configured without
            # --debug-trycompile, or configured again since.
            checks[var] = Check(var, br.get('exitCode') == 0, None, None,
                                None)
            continue
        with open(os.path.join(src, progs[0])) as f:
            text = f.read()
        cc = _command(br.get('stdout', ''), ' -c ')
        ld = _command(br.get('stdout', ''), '-o cmTC_')
        flags = [t for t in cc if t[:2] in ('-D', '-U')
                 or t.startswith('-std=')]
        libs = [t for t in ld if t.startswith('-l')]
        suffix = os.path.splitext(progs[0])[1]
        checks[var] = Check(var, br.get('exitCode') == 0,
                            'C' if suffix == '.c' else 'CXX', text, suffix,
                            flags, libs)
    return checks


_DIRECTIVE = re.compile(r'(\s*)#(cmakedefine01|cmakedefine)\s+(\w+)(.*)$')


def _render(rest, var, value):
    """REST of a #cmakedefine line with ${VAR} and @VAR@ as VALUE; other
    references are refused (they would need CMake's variables)."""
    out = rest.replace('${%s}' % var, value).replace('@%s@' % var, value)
    if re.search(r'\$\{\w+\}|@\w+@', out):
        raise CheckError('%s: a line with other variables: %s' % (var, rest))
    return out


def template(configured, tmpl, checks, follows=None, values=None):
    """The template of a configured header: CONFIGURED is CMake's output,
    TMPL its input (configure_file keeps one line per line).  Returns
    (text, probes used, values used); text is None when no line depends
    on a check or a value: the header is kept as it is."""
    follows, values = follows or {}, values or {}
    out_lines, in_lines = configured.split('\n'), tmpl.split('\n')
    if len(out_lines) != len(in_lines):
        raise CheckError('configured file and template differ in length')
    res, probes, used = [], [], []
    for o, t in zip(out_lines, in_lines):
        m = _DIRECTIVE.match(t)
        name = m[3] if m else None
        var = follows.get(name, name)
        if m and var in checks:
            if checks[var].source is None:
                raise CheckError('%s: the program of its check %s is gone: '
                                 'configure afresh with --debug-trycompile '
                                 'and read before configuring again'
                                 % (name, var))
            ind, kind, _, rest = m.groups()
            if checks[var].ok is None:
                # A header probe (includes): CMake's value is the line.
                ok = (o.strip() == '#define %s 1' % name
                      if kind == 'cmakedefine01'
                      else o.startswith('%s#define %s' % (ind, name)))
                checks[var] = dataclasses.replace(checks[var], ok=ok)
            if kind == 'cmakedefine01':
                yes = '%s#define %s 1' % (ind, name)
                no = '%s#define %s 0' % (ind, name)
            elif checks[var].ok and o.startswith('%s#define %s' % (ind, name)):
                # As CMake rendered it (HAVE_BACKTRACE is TRUE).
                yes, no = o, '%s/* #undef %s */' % (ind, name)
            else:
                yes = '%s#define %s%s' % (ind, name, _render(rest, name, '1'))
                no = '%s/* #undef %s */' % (ind, name)
            if o != (yes if checks[var].ok else no):
                raise CheckError('%s: configured as %r, not as its check '
                                 '%s says' % (name, o, var))
            if '@' in yes + no:
                raise CheckError('%s: an @ in its lines' % name)
            res.append('@?%s@%s@%s' % (var, yes, no))
            if var not in probes:
                probes.append(var)
            continue
        hit = [v for v in values if re.match(r'\s*#define\s+%s\b' % v, o)]
        if hit:
            v = hit[0]
            m2 = re.match(r'(\s*#define\s+%s\s+)"(.*)"\s*$' % v, o)
            m3 = re.match(r'(\s*#define\s+%s\s+)[\w.]+\s*$' % v, o)
            if m2:
                res.append('%s"@{%s}"' % (m2[1], v))
            elif m3:
                res.append('%s@{%s}' % (m3[1], v))
            else:
                raise CheckError('%s: neither a string nor a word: %s'
                                 % (v, o))
            used.append(v)
            continue
        if '@?' in o or '@{' in o:
            raise CheckError('a configured line looks like a marker: %s' % o)
        res.append(o)
    if not probes and not used:
        return None, [], []
    return '\n'.join(res), probes, used


def config_makefile(generator, headers, probes, checks, values,
                    libprobes=None):
    """The Makefile of the configuration directory.  HEADERS: the kept
    paths of the templated headers (template kept as <path>.in, header
    made in the objdir at <path>); PROBES: the checks to run, their
    programs kept as probes/<var><suffix>; VALUES: {name: make
    expression} for @{name}."""
    out = ['# Generated by %s; do not edit.' % generator,
           '# Runs the host checks of the CMake configuration (probes) and',
           '# makes the configured headers from their templates.',
           '', '.include <bsd.hostinit.mk>', '']
    out.append('PROBES=\t\t%s' % ' '.join(probes))
    for v in probes:
        c = checks[v]
        out.append('PROBE_SRC.%s=\t${IMPORT_KEPTDIR}/probes/%s%s'
                   % (v, v, c.suffix))
        out.append('PROBE_CC.%s=\t${HOST_%s}' % (v, 'CC' if c.lang == 'C'
                                                 else 'CXX'))
        out.append('PROBE_FLAGS.%s=\t%s' % (v, ' '.join(
            shlex.quote(f) for f in c.flags)))
        libs, deps = [], []
        for x in c.libs:
            lv = (libprobes or {}).get(x[2:])
            if lv and lv != v:
                # Linked where the library's own probe found it (no
                # libdl on the BSDs: dlopen is in libc).
                libs.append("$$(grep -qx '%s=1' probe.%s && echo %s)"
                            % (lv, lv, x))
                deps.append('probe.%s' % lv)
            else:
                libs.append(x)
        out.append('PROBE_LIBS.%s=\t%s' % (v, ' '.join(libs)))
        if deps:
            out.append('probe.%s: %s' % (v, ' '.join(deps)))
    out.append('')
    out.append('HEADERS=\t%s' % ' '.join(headers))
    for name, expr in sorted(values.items()):
        out.append('VALUE.%s=\t%s' % (name, expr))
    out += ['',
            'realall: probes.mk ${HEADERS}',
            '',
            '.for p in ${PROBES}',
            'probe.${p}: ${PROBE_SRC.${p}}',
            '\t@if ${PROBE_CC.${p}} ${PROBE_FLAGS.${p}} -o ${.TARGET}.out \\',
            '\t    ${PROBE_SRC.${p}} ${PROBE_LIBS.${p}} >/dev/null 2>&1; \\',
            '\tthen echo ${p}=1; else echo ${p}=0; fi > ${.TARGET}',
            '\t@rm -f ${.TARGET}.out',
            'CLEANFILES+=\tprobe.${p}',
            '.endfor',
            '',
            'probes.mk: ${PROBES:S/^/probe./}',
            '\t${_MKTARGET_CREATE}',
            '\tcat ${.ALLSRC} > ${.TARGET}',
            'CLEANFILES+=\tprobes.mk',
            '',
            '# @?VAR@yes@no takes the form for VAR\'s probe; @{NAME} is',
            '# VALUE.NAME.',
            'MKHEADER=\t${TOOL_AWK} -F@ \\',
            '\t\'FILENAME == ARGV[1] { split($$0, kv, "="); '
            'r[kv[1]] = kv[2]; next } \\',
            '\t /^@\\?/ { v = substr($$2, 2); if (!(v in r)) { '
            'print "no probe " v > "/dev/stderr"; exit 1 } \\',
            '\t\tprint (r[v] == 1 ? $$3 : $$4); next } \\',
            '\t { print }\'',
            '',
            '.for h in ${HEADERS}',
            '${h}: ${IMPORT_KEPTDIR}/${h}.in probes.mk ${VALUES_STAMP}',
            '\t${_MKTARGET_CREATE}',
            '\tmkdir -p ${.TARGET:H}',
            '\t${MKHEADER} probes.mk ${IMPORT_KEPTDIR}/${h}.in \\',
            '\t    ${VALUES_SED} > ${.TARGET}.tmp && mv ${.TARGET}.tmp '
            '${.TARGET}',
            'CLEANFILES+=\t${h}',
            '.endfor',
            '']
    sed = ' '.join("-e 's|@{%s}|'\"${VALUE.%s}\"'|g'" % (n, n)
                   for n in sorted(values))
    # values.cur holds the values and changes only when one does (another
    # MACHINE built in the same object directory), so the headers that
    # use them are made again then and only then.
    stamp = ['VALUES_STAMP=\tvalues.cur',
             '.if ${.OBJDIR} != ${.CURDIR} && exists(${.OBJDIR})',
             '_VALUES!=\tv=$$(printf "%%s\\n" %s); '
             'f=${.OBJDIR}/values.cur; '
             '[ "$$v" = "$$(cat $$f 2>/dev/null)" ] || '
             'printf "%%s\\n" "$$v" > $$f; echo'
             % ' '.join('"${VALUE.%s}"' % n for n in sorted(values)),
             '.endif',
             'values.cur:',
             '\tprintf "%%s\\n" %s > ${.TARGET}'
             % ' '.join('"${VALUE.%s}"' % n for n in sorted(values)),
             'CLEANFILES+=\tvalues.cur', '']
    out[out.index('realall: probes.mk ${HEADERS}'):
        out.index('realall: probes.mk ${HEADERS}')] = (
        ['VALUES_SED=\t| ${TOOL_SED} %s' % sed] + stamp if values
        else ['VALUES_SED=', 'VALUES_STAMP=', ''])
    out += ['.include <bsd.obj.mk>', '.include <bsd.clean.mk>']
    return '\n'.join(out) + '\n'


def templates_of(builddir):
    """CMake's own inputs (build.ninja's regeneration rule), by path:
    the configure_file templates are among them."""
    with open(os.path.join(builddir, 'build.ninja')) as f:
        text = f.read().replace('$\n', ' ')
    m = re.search(r'^build build\.ninja[^\n]*?: RERUN_CMAKE \|([^\n]*)$',
                  text, re.M)
    if not m:
        raise CheckError('%s: no regeneration rule in build.ninja' % builddir)
    return [p.replace('$ ', ' ') for p in m[1].split()]


def find_template(kept, inputs, srcroot):
    """The template (srcroot-relative) CMake configured KEPT from: an
    input named KEPT's name + .cmake or .in whose directory ends as
    KEPT's does (include/llvm/Config/config.h from
    llvm/include/llvm/Config/config.h.cmake)."""
    root = os.path.realpath(srcroot) + os.sep
    d, base = os.path.split(kept)
    best, score = [], 0
    for p in inputs:
        rp = os.path.realpath(p)
        if not rp.startswith(root):
            continue
        rel = rp[len(root):]
        pd, pb = os.path.split(rel)
        if pb not in (base + '.cmake', base + '.in'):
            continue
        a, b = d.split('/'), pd.split('/')
        n = 0
        while n < min(len(a), len(b)) and a[-1 - n] == b[-1 - n]:
            n += 1
        if n > score:
            best, score = [rel], n
        elif n == score and n:
            best.append(rel)
    if len(best) != 1:
        return None
    return best[0]


def include_check(var, header):
    """A probe for a header CMake decided from the platform rather than
    checked (LLVM's HAVE_MACH_MACH_H, set for Apple, unset for the other
    systems it knows): the program check_include_file would compile.
    Its result is taken from the configured line."""
    return Check(var, None, 'C', '#include <%s>\n\nint main(void)\n{\n'
                 '  return 0;\n}\n' % header, '.c')


def host_config(targets, builddir, srcroot, follows=None, values=None,
                includes=None):
    """The probes for the kept files of TARGETS (host tools read from
    BUILDDIR).  INCLUDES: {variable: header} probed by include_check.
    Returns (templates {kept path: text}, probes [var], checks {var:
    Check}, libprobes {lib: var}, values used); empty when nothing
    depends on a check."""
    checks = read(builddir)
    for var, header in (includes or {}).items():
        checks[var] = include_check(var, header)
    inputs = templates_of(builddir)
    kept = sorted({k for t in targets.values() for k in t.kept})
    tmpls, probes, used = {}, [], []
    for k in kept:
        src = find_template(k, inputs, srcroot)
        if src is None:
            continue
        with open(os.path.join(builddir, k)) as f:
            configured = f.read()
        with open(os.path.join(srcroot, src)) as f:
            tmpl = f.read()
        names = set(checks) | set(follows or {}) | set(values or {})
        if not any(re.search(r'\b%s\b' % re.escape(n), tmpl)
                   for n in names):
            continue                # depends on no check: kept as it is
        try:
            text, pr, us = template(configured, tmpl, checks, follows, values)
        except CheckError as e:
            raise CheckError('%s (from %s): %s' % (k, src, e))
        if text is not None:
            tmpls[k] = text
            probes += [p for p in pr if p not in probes]
            used += [u for u in us if u not in used]
    missing = set(values or {}) - set(used)
    if missing:
        raise CheckError('values set but configured in no kept header: %s'
                         % ' '.join(sorted(missing)))
    unused = set(includes or {}) - set(probes)
    if unused:
        raise CheckError('header probes in no kept header: %s'
                         % ' '.join(sorted(unused)))
    # The libraries the targets link, and those the probes link: each is
    # used where its own check (`Looking for X in L') found it.
    libprobes = {}
    wanted = [lib for t in targets.values() for lib in t.syslibs]
    wanted += [x[2:] for v in probes for x in checks[v].libs]
    for lib in wanted:
        cs = [c for c in checks.values() if c.source and c.lib() == lib]
        if cs and lib not in libprobes:
            libprobes[lib] = cs[0].var
            if cs[0].var not in probes:
                probes.append(cs[0].var)
    for v in probes:
        checks[v] = portable(checks[v], srcroot, builddir)
    return tmpls, probes, checks, libprobes, used


def portable(c, srcroot, builddir):
    """Check C with no path of the configuring machine: an #include of
    a file in the source tree becomes one relative to it, found with
    -I${IMPORT_SRCDIR}; any other mention of either tree is refused."""
    src = re.sub(r'#(\s*)include\s*[<"]%s/([^>"]+)[>"]' % re.escape(srcroot),
                 r'#\1include <\2>', c.source)
    flags = list(c.flags)
    if src != c.source:
        flags.append('-I${IMPORT_SRCDIR}')
    for root in (srcroot, builddir):
        if root in src or any(root in f for f in flags):
            raise CheckError('%s: its program names %s' % (c.var, root))
    return dataclasses.replace(c, source=src, flags=flags)
