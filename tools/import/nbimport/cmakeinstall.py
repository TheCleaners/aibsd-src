"""What upstream's CMake install installs, and from where.

A configured CMake tree's install is a set of scripts
(cmake_install.cmake, one per directory, the top one including the
others) of file(INSTALL ...) statements, guarded by the component they
belong to, and LLVM's install_symlink() calls.  After a real install
(cmake --install, or ninja install), install_manifest.txt in the build
tree lists every file it put down.  The manifest is the truth: plan()
says, for each of its files, which statement installed it and from what
file, and fails if any is left unexplained:

  - a target's artifact (TYPE EXECUTABLE, STATIC_LIBRARY,
    SHARED_LIBRARY): the program or library, built by its own Makefile;
  - a file or program (TYPE FILE, PROGRAM), maybe renamed;
  - a file under a directory copied whole (TYPE DIRECTORY, with
    FILES_MATCHING patterns): the file at the same path below the
    directory copied (a later statement wins, as it overwrites);
  - a symbolic link (install_symlink(NAME TARGET DIR ...)).
"""

import fnmatch
import os
import re

from .ninjagraph import ReadError


class InstallError(ReadError):
    pass


# A CMake argument: quoted (with \-escapes) or bare.
_ARG = re.compile(r'"((?:[^"\\]|\\.)*)"|([^\s()"]+)')
# file(INSTALL ...) keywords that end the FILES list.
_KEYWORDS = {'FILES_MATCHING', 'PERMISSIONS', 'USE_SOURCE_PERMISSIONS',
             'FILE_PERMISSIONS', 'DIRECTORY_PERMISSIONS', 'REGEX',
             'PATTERN', 'EXCLUDE', 'OPTIONAL', 'MESSAGE_NEVER',
             'MESSAGE_LAZY', 'MESSAGE_ALWAYS', 'RENAME', 'TYPE',
             'DESTINATION', 'FOLLOW_SYMLINK_CHAIN'}
_TARGET_TYPES = ('EXECUTABLE', 'STATIC_LIBRARY', 'SHARED_LIBRARY',
                 'MODULE_LIBRARY')


def _unescape(s):
    return re.sub(r'\\(.)', r'\1', s)


def _commands(path):
    """(name, [args]) of the CMake script PATH, in order; a command's
    arguments may span lines."""
    with open(path) as f:
        text = f.read()
    i, n = 0, len(text)
    while i < n:
        m = re.compile(r'\s*(?:#[^\n]*\n\s*)*([A-Za-z_][A-Za-z0-9_]*)\s*\(').match(text, i)
        if not m:
            j = text.find('\n', i)
            i = n if j < 0 else j + 1
            continue
        name, j, depth, args = m.group(1), m.end(), 1, []
        while j < n and depth:
            c = text[j]
            if c == '"':
                a = _ARG.match(text, j)
                if not a:
                    raise InstallError('%s: an unclosed string' % path)
                args.append(_unescape(a.group(1)))
                j = a.end()
            elif c == '(':
                depth += 1
                j += 1
            elif c == ')':
                depth -= 1
                j += 1
            elif c.isspace():
                j += 1
            else:
                a = _ARG.match(text, j)
                if not a:
                    raise InstallError('%s: cannot read near %r'
                                       % (path, text[j:j + 40]))
                args.append(a.group(2))
                j = a.end()
        yield name.lower(), args
        i = j


def statements(builddir):
    """Upstream's install statements, in the order the install runs
    them: dicts with component, kind (a file(INSTALL) TYPE, or
    'SYMLINK'), dest (under the prefix), files (absolute), rename, and
    dir: the script's directory, under BUILDDIR."""
    out = []

    def walk(script):
        here = os.path.relpath(os.path.dirname(script), builddir)
        stack = []              # per open if(): its component or None
        prefix = None
        for name, args in _commands(script):
            if name == 'if':
                comp = None
                if args[:3] == ['CMAKE_INSTALL_COMPONENT', 'STREQUAL',
                                args[2] if len(args) > 2 else None]:
                    comp = args[2]
                stack.append(comp)
            elif name == 'endif':
                stack.pop()
            elif name in ('else', 'elseif'):
                if stack and stack[-1] is not None:
                    stack[-1] = None
            elif name == 'include' and args and \
                    args[0].endswith('/cmake_install.cmake'):
                walk(args[0])
            elif name == 'set' and args[:1] == ['CMAKE_INSTALL_PREFIX'] \
                    and len(args) == 2:
                prefix = prefix or args[1].rstrip('/')
            elif name == 'file' and args[:1] == ['INSTALL']:
                comp = next((c for c in reversed(stack) if c), None)
                out.append(_install(args, comp, script, prefix))
                out[-1]['dir'] = here
            elif name == 'install_symlink':
                comp = next((c for c in reversed(stack) if c), None)
                out.append({'component': comp, 'kind': 'SYMLINK',
                            'dest': args[2], 'files': [args[1]],
                            'rename': args[0], 'dir': here})

    walk(os.path.join(builddir, 'cmake_install.cmake'))
    return out


def _install(args, comp, script, prefix=None):
    kw = {}
    files = []
    i = 1
    while i < len(args):
        a = args[i]
        if a in ('DESTINATION', 'TYPE', 'RENAME'):
            kw[a] = args[i + 1]
            i += 2
        elif a == 'FILES':
            i += 1
            while i < len(args) and args[i] not in _KEYWORDS:
                files.append(args[i])
                i += 1
        else:
            i += 1
    dest = kw.get('DESTINATION', '')
    pre = '${CMAKE_INSTALL_PREFIX}'
    # A destination the project made absolute names the prefix itself.
    if prefix and (dest + '/').startswith(prefix + '/'):
        dest = pre + dest[len(prefix):]
    if not dest.startswith(pre):
        raise InstallError('%s: installs outside the prefix: %s'
                           % (script, dest))
    return {'component': comp, 'kind': kw.get('TYPE'),
            'dest': dest[len(pre):].strip('/'), 'files': files,
            'rename': kw.get('RENAME')}


def manifest(builddir, prefix):
    """The files the install put down, as paths under PREFIX."""
    out = []
    with open(os.path.join(builddir, 'install_manifest.txt')) as f:
        for line in f:
            p = line.strip()
            if not p:
                continue
            i = p.find(prefix + '/')
            if i < 0:
                raise InstallError('installed outside %s: %s' % (prefix, p))
            # A DESTINATION of "." is in the name.
            out.append(os.path.normpath(p[i + len(prefix) + 1:]))
    return out


def plan(builddir, prefix, leave=()):
    """{installed path under PREFIX: (component, kind, source)}: kind
    'target' (source: the artifact), 'file', 'program', or 'link'
    (source: what the link points at, in the same directory).  The
    manifest lists no link install_symlink() makes; a link among a
    target's artifacts (clang, to clang-23) it lists as a file.
    Without the files whose path matches one of LEAVE's patterns."""
    sts = statements(builddir)
    direct, dirs = {}, []
    for s in sts:
        k = s['kind']
        if k == 'SYMLINK':
            direct[os.path.join(s['dest'], s['rename'])] = (
                s['component'], 'link', s['files'][0])
        elif k == 'DIRECTORY':
            dirs.append(s)
        elif k in _TARGET_TYPES or k in ('FILE', 'PROGRAM'):
            kind = 'target' if k in _TARGET_TYPES else k.lower()
            for f in s['files']:
                name = s['rename'] or os.path.basename(f)
                direct[os.path.join(s['dest'], name)] = (
                    s['component'], kind, f)
        else:
            raise InstallError('install of TYPE %s: %s' % (k, s['files']))
    out, lost = {}, []
    for p in dict.fromkeys(manifest(builddir, prefix)):
        if any(fnmatch.fnmatchcase(p, m) for m in leave):
            continue
        if p in direct:
            out[p] = direct[p]
            continue
        for s in reversed(dirs):
            got = None
            for d in s['files']:
                base = '' if d.endswith('/.') or d.endswith('/') \
                    else os.path.basename(d)
                top = os.path.normpath(os.path.join(s['dest'], base))
                if not p.startswith(top + '/'):
                    continue
                src = os.path.join(d, os.path.relpath(p, top))
                if os.path.lexists(src):
                    got = os.path.normpath(src)
            if got:
                out[p] = (s['component'], 'file', got)
                break
        else:
            lost.append(p)
    for p, (comp, kind, src) in list(out.items()):
        if kind == 'target' and os.path.islink(src):
            to = os.readlink(src)
            if '/' in to:
                raise InstallError('%s: a link to %s' % (src, to))
            out[p] = (comp, 'link', to)
    for p, v in direct.items():
        if v[1] == 'link':
            if os.path.join(os.path.dirname(p), v[2]) not in out:
                raise InstallError('%s: a link to %s, which is not '
                                   'installed' % (p, v[2]))
            out[p] = v
    if lost:
        raise InstallError('installed by no statement read: %s%s'
                           % (' '.join(lost[:8]),
                              ' ...' if len(lost) > 8 else ''))
    return out


def installed(p, raw, builddir):
    """From plan P and the file API's targets RAW ({name: target}):
    {CMake target: {'dir': its install directory, 'name': its installed
    file, 'names': every name upstream installs it by (links included),
    'links': [(link, what it points at)]}}."""
    by_artifact = {}
    for n, j in raw.items():
        for a in j.get('artifacts', []):
            by_artifact[os.path.normpath(os.path.join(builddir,
                                                      a['path']))] = n
    by_real = {os.path.realpath(a): n for a, n in by_artifact.items()}
    owner, out = {}, {}
    for path, (comp, kind, src) in sorted(p.items()):
        if kind != 'target':
            continue
        n = by_artifact.get(os.path.normpath(src))
        if n is None:
            # A versioned library is installed under each of its names
            # (libx.so, libx.so.1, libx.so.1.2), links in the build
            # tree to the one file; the file API names one of them.
            n = by_real.get(os.path.realpath(src))
        if n is None and comp in raw and raw[comp]['type'] in \
                ('EXECUTABLE', 'STATIC_LIBRARY', 'SHARED_LIBRARY'):
            n = comp    # LLVM's versioned program (clang-23), by component
        if n is None:
            raise InstallError('%s: installed from %s, of no target'
                               % (path, src))
        d = os.path.dirname(path)
        e = out.setdefault(n, {'dir': d, 'name': None, 'names': set(),
                               'links': []})
        if e['dir'] != d:
            raise InstallError('%s: installed in %s and %s'
                               % (n, e['dir'], d))
        if e['name'] and raw[n]['type'] == 'EXECUTABLE':
            raise InstallError('%s: installed as %s and %s'
                               % (n, e['name'], os.path.basename(path)))
        if raw[n]['type'] == 'EXECUTABLE' or e['name'] is None:
            e['name'] = os.path.basename(path)
        e['names'].add(os.path.basename(path))
        owner[path] = n
    # Links, to whatever their chain ends at.
    links = {k: v[2] for k, v in p.items() if v[1] == 'link'}
    for path in sorted(links):
        to = path
        seen = set()
        while to in links:
            if to in seen:
                raise InstallError('%s: a cycle of links' % path)
            seen.add(to)
            to = os.path.join(os.path.dirname(to), links[to])
        if to not in owner:
            raise InstallError('%s: a link to %s, of no target'
                               % (path, to))
        e = out[owner[to]]
        if os.path.dirname(path) != e['dir']:
            raise InstallError('%s: a link outside %s' % (path, e['dir']))
        e['links'].append((os.path.basename(path), links[path]))
        e['names'].add(os.path.basename(path))
    for e in out.values():
        e['names'] = sorted(e['names'])
    return out


def component_dirs(builddir):
    """{component: [the directories of the scripts installing it]}."""
    out = {}
    for s in statements(builddir):
        out.setdefault(s['component'] or 'unspecified', set()).add(s['dir'])
    return {c: sorted(d) for c, d in out.items()}


def files(p, builddir, srcroot, copies):
    """From plan P: {component: [(path under the prefix, origin,
    program?)]} of what is installed as files, origin '@S/<source>',
    '@K/<kept build-tree file>' or '@B/<built build-tree file>'."""
    out = {}
    for path, (comp, kind, src) in sorted(p.items()):
        if kind not in ('file', 'program'):
            continue
        src = os.path.normpath(src)
        if src.startswith(srcroot + '/'):
            origin = '@S/' + os.path.relpath(src, srcroot)
        elif src.startswith(builddir + '/'):
            how, frm = copies.origin(src)
            rel = os.path.relpath(src, builddir)
            if how == 'copy':
                origin = '@S/' + os.path.relpath(frm, srcroot)
            elif how == 'configured':
                origin = '@K/' + rel
            else:
                origin = '@B/' + rel
        else:
            raise InstallError('%s: installed from %s, outside the trees'
                               % (path, src))
        # Destinations as written ('lib/cmake/llvm/./AddLLVM.cmake'):
        # normalized, as a destdir's log names them.
        out.setdefault(comp or 'unspecified', []).append(
            (os.path.normpath(path), origin, kind == 'program'))
    return out
