"""A project's import description: <project>/import.conf (TOML).

    name     = "linux-drm"        vendor branch vendor/<name>,
                                  tags <name>-<tag>
    title    = "drm from Linux"   what the import commit says it imports
    upstream = "https://..."      where the source comes from (a note)
    tag      = "v7.3.7"           the imported upstream tag; `vendor
    commit   = "c75c928..."       import' updates both
    dist     = "dist"             pristine tree, relative to the project
    exclude  = ["llvm/test"]      upstream paths, under [paths] entries,
                                  not imported (test suites, run from
                                  an upstream checkout instead)

    [paths]                       upstream path -> path under dist;
    "drivers/gpu/drm" = "drm"     directories or single files;
                                  "." = "." is all of upstream

    [license]
    permissive = ['MIT', ...]     SPDX ids (regular expressions) that
                                  count as permissive
    allowlist  = "file"           files allowed despite a non-permissive
                                  license, relative to the project

    [cmake.<name>]                a CMake configuration the build files
                                  are generated from (vendor cmake -c)
    source   = "llvm"             the CMake project, under dist
    args     = ["-D...", ...]     cmake arguments (no paths of the
                                  configuring machine; @TOP@ is the top
                                  of the project's own tree, for what
                                  another import there holds, and with a
                                  toolchain @NETBSD_TRIPLE@ and
                                  @NETBSD_SYSROOT@ are the target's)
    targets  = ["clang", ...]     what to build and read
    output   = "host"             where the generated files go, under
                                  the project; its Makefile.inc is
                                  hand-written and kept
    top      = true               output is from the top of the tree:
                                  an import under sys/ (for kernels)
                                  whose userland libraries build
                                  elsewhere (compiler-rt's sanitizers,
                                  in external/bsd/compiler_rt)
    host     = true               host tools (vendor cmake -H)
    follow   = {NAME = "CHECK"}   as vendor cmake -F
    value    = {NAME = "EXPR"}    as vendor cmake -V
    external = ["z"]              as vendor cmake -x
    includes = {NAME = "HEADER"}  as vendor cmake -I
    toolchain = "netbsd.cmake"    a CMake toolchain file in tools/import,
                                  for a NetBSD target; it
                                  reads the target from the environment
                                  (NETBSD_TOOLDIR, NETBSD_SYSROOT,
                                  NETBSD_TRIPLE, NETBSD_ARCH), which
                                  vendor cmake -c requires
    monorepo = {llvm = "external/apache2/llvm/dist/llvm"}
                                  upstream directories beside the
                                  dist's that another import holds,
                                  from the top of the tree; vendor
                                  links them with the dist's own in
                                  the build directory and configures
                                  there
    native   = ["llvm-tblgen"]    programs the target build runs on the
                                  building host, from build.sh's tools
                                  (TOOLDIR/bin/nb<name>): vendor links
                                  them as LLVM_NATIVE_TOOL_DIR, and the
                                  Makefiles run ${IMPORT_TOOL.<name>},
                                  which the Makefile.inc sets
    install  = true               what upstream installs, as it
                                  installs it: vendor runs its install
                                  (into BUILDDIR/.install), and the
                                  import is the libraries and programs
                                  installed, with what they link, each
                                  installed where upstream puts it
                                  under CMAKE_INSTALL_PREFIX, and the
                                  other installed files (headers, CMake
                                  packages, scripts) as one files
                                  target per install component
    leave    = ["bin/*.bat"]      patterns of installed files, under the
                                  prefix, that the import leaves out
    target_paths = ["FALLBACK_DATA_DIRS"]
                                  options of the project whose values
                                  are paths on the target (searched at
                                  run time), as the install prefix is
    switch   = "MKLLVM"           the MK switch that builds the whole
                                  output (its top Makefile's SUBDIR)
    parts    = {MKLLVMRT = {without = ["tools/clang"]}}
                                  when the switch is off, another
                                  builds a part: what is not defined
                                  under those CMake directories; what
                                  the part needs must be in it
    compat   = ["LLVM"]           the libraries a compat build (MLIBDIR:
                                  i386 on amd64) makes, with what they
                                  link: its own branch of the top
                                  Makefile's SUBDIR
    merge    = true               one output for every MACHINE_ARCH: a
                                  NetBSD target's configuration, run
                                  once per port (NETBSD_ARCH), each
                                  run merged into the output (its
                                  Makefiles' lines that differ under
                                  .if ${IMPORT_ARCH}; archmerge)
    per_arch = ["include/x.h"]    with merge: kept files that differ
                                  from port to port (the configured
                                  triple), kept per port in
                                  kept-<arch>/, which the Makefiles
                                  reach as ${IMPORT_KEPTDIR.md}; any
                                  other kept file must be the same
    patches  = ["compat/x.patch"] changes to files of dist/ (diff -u,
                                  with a/ and b/) that no flag or header
                                  of ours can make: vendor configures a
                                  copy of dist/ with them (BUILDDIR.src),
                                  and keeps the changed files the build
                                  reads, headers too, in the output's
                                  patched/; its patched.mk, which the
                                  Makefile.inc includes, puts them in
                                  dist/'s place, with clang only
    made     = ["shaders/*.h"]    files of the build tree, headers,
                                  sources and objects, that rules of
                                  the hand-written Makefile.inc make,
                                  as build.sh cannot run upstream's
                                  commands: headers under the same names
                                  in the objdir, sources by their name
                                  alone; an object it also links
    fragment = "x86_64.mk"        write the one target's sources and
    prefix   = "BUILTINS"         flags as PREFIX_ variables to this
                                  file in output (bsdmk.fragment), for
                                  a library that compiles them into
                                  itself, in place of Makefiles

    [meson.<name>]                a meson configuration for a NetBSD
                                  target (vendor meson -c), from the
                                  environment as for netbsd.cmake
    source   = "."                the meson project, under dist
    args     = ["-D...", ...]     meson options (no paths of the
                                  configuring machine)
    targets  = ["GL", ...]        meson targets to build and read
    output   = "external/..."     where the generated files go, under
                                  the project; with top, from the top
                                  of the NetBSD source tree (for an
                                  xsrc project, the tree vendor runs
                                  from); Makefile.inc hand-written
    top      = true
    compiler = "gcc"              the cross compiler meson tests its
                                  flags against: gcc (build.sh's
                                  default) or clang
    include  = ["compat/x.h"]     headers of the project (beside dist/)
                                  the cross compiler includes first, or
                                  directories ("compat/include/") it
                                  searches last, as the hand-written
                                  Makefile.inc has them
    external = ["z"]              as vendor meson -x; also a static
                                  library found in the sysroot, which
                                  the Makefile.inc names the tree's
                                  own of
    only     = {SPIRV = ["cl"]}   a library some of the targets do not
                                  need, though upstream links it to
                                  them: the targets that link it
    without  = ["-DHAVE_X"]       compile flags left out
    patches  = ["compat/x.patch"] changes to files of dist/ (diff -u,
                                  with a/ and b/) that no flag or header
                                  of ours can make: the configuration
                                  has the files with them, and those
                                  the build reads are kept; needs
                                  crates (its layout of links)
    crates   = "external/mit/rust-crates"
                                  the configuration has Rust code: the
                                  directory, from the top of the
                                  project's tree, of the crates (the
                                  subprojects of the project's .wrap
                                  files), as vendor crates unpacks them

    [meson.<name>.switch.<MKVAR>] what of the configuration follows a
                                  build switch, an MK variable that
                                  is "no" or not: the configuration
                                  is the one of the switch on, and
                                  the Makefiles hold both (a meson
                                  option that only sets macros and
                                  picks sources; Mesa's video-codecs)
    flags    = {"-DX=1" = "-DX=0"}  a compile flag as configured, and
                                  what it is with the switch off
                                  ("": nothing)
    sources  = ["src/a.c", ...]   sources (under source) compiled
                                  only with the switch on
    targets  = ["vulkan_x", ...]  targets built only with the switch
                                  on, with what only they need
    files    = ["src/x.json", ...]  files (under source, or made in the
                                  build directory) installed only with
                                  the switch on
"""

import os
import re
import tomllib
from dataclasses import dataclass, field

DEFAULT_PERMISSIVE = ['MIT', 'X11', 'ISC', 'Zlib', r'BSD-[0-9A-Za-z.-]+',
                      '0BSD', r'CC0-1\.0']


class ConfigError(Exception):
    pass


@dataclass
class CMakeConfig:
    name: str
    source: str
    args: list
    targets: list
    output: str
    host: bool = False
    follow: dict = field(default_factory=dict)
    value: dict = field(default_factory=dict)
    external: list = field(default_factory=list)
    includes: dict = field(default_factory=dict)
    toolchain: str = ''
    monorepo: dict = field(default_factory=dict)
    fragment: str = ''
    prefix: str = ''
    top: bool = False
    native: list = field(default_factory=list)
    install: bool = False
    switch: str = ''
    parts: dict = field(default_factory=dict)
    compat: list = field(default_factory=list)
    merge: bool = False
    per_arch: list = field(default_factory=list)
    patches: list = field(default_factory=list)
    made: list = field(default_factory=list)
    leave: list = field(default_factory=list)


@dataclass
class PatchedConfig:
    """[patched.NAME]: files of dist/ with patches, for hand-written
    Makefiles (vendor patched)."""
    name: str
    output: str
    patches: list
    top: bool = False


def _patched_configs(conf, where):
    out = {}
    for name, c in conf.get('patched', {}).items():
        if set(c) - {'output', 'patches', 'top'} or not c.get('patches') \
                or not c.get('output'):
            raise ConfigError('%s: [patched.%s]: output, patches and top '
                              'only, the first two needed' % (where, name))
        for v in c['patches'] + [c['output']]:
            if os.path.isabs(v) or '..' in v.split('/'):
                raise ConfigError('%s: [patched.%s]: bad path %s'
                                  % (where, name, v))
        out[name] = PatchedConfig(name, c['output'], list(c['patches']),
                                  bool(c.get('top', False)))
    return out


_CMAKE_KEYS = {'source', 'args', 'targets', 'output', 'host', 'follow',
               'value', 'external', 'includes', 'toolchain', 'monorepo',
               'fragment', 'prefix', 'top', 'native', 'install',
               'switch', 'parts', 'compat', 'merge', 'per_arch',
               'target_paths', 'patches', 'made', 'leave'}


def _cmake_configs(conf, where):
    out = {}
    for name, c in conf.get('cmake', {}).items():
        bad = set(c) - _CMAKE_KEYS
        missing = {'source', 'args', 'targets', 'output'} - set(c)
        if bad or missing:
            raise ConfigError('%s: [cmake.%s]: %s' % (
                where, name, 'unknown ' + ' '.join(sorted(bad)) if bad
                else 'no ' + ' '.join(sorted(missing))))
        if c.get('host') and c.get('toolchain'):
            raise ConfigError('%s: [cmake.%s]: host tools take no '
                              'toolchain file' % (where, name))
        for k in ('source', 'output', 'toolchain'):
            v = c.get(k, '')
            if os.path.isabs(v) or '..' in v.split('/'):
                raise ConfigError('%s: [cmake.%s]: bad %s %s'
                                  % (where, name, k, v))
        for k, v in c.get('monorepo', {}).items():
            if (os.path.isabs(v) or '..' in v.split('/')
                    or '/' in k or k in ('', '.', '..')):
                raise ConfigError('%s: [cmake.%s]: bad monorepo %s = %s'
                                  % (where, name, k, v))
        for n in c.get('native', []):
            if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.-]*', n):
                raise ConfigError('%s: [cmake.%s]: bad native %s'
                                  % (where, name, n))
        if c.get('native') and not c.get('toolchain'):
            raise ConfigError('%s: [cmake.%s]: native tools are for a '
                              'NetBSD target' % (where, name))
        if c.get('install') and (c.get('host') or c.get('fragment')):
            raise ConfigError('%s: [cmake.%s]: install is for target '
                              'Makefiles' % (where, name))
        for k in [c.get('switch', '')] + list(c.get('parts', {})):
            if k and not re.fullmatch(r'MK[A-Z0-9_]+', k):
                raise ConfigError('%s: [cmake.%s]: bad switch %s'
                                  % (where, name, k))
        if c.get('compat') and (not c.get('toolchain') or not all(
                isinstance(n, str) and n for n in c['compat'])):
            raise ConfigError('%s: [cmake.%s]: compat = [target names], '
                              'for a NetBSD target' % (where, name))
        if c.get('parts') and not c.get('switch'):
            raise ConfigError('%s: [cmake.%s]: parts need a switch'
                              % (where, name))
        for k, v in c.get('parts', {}).items():
            if set(v) != {'without'} or not v['without'] or any(
                    os.path.isabs(d) or '..' in d.split('/')
                    for d in v['without']):
                raise ConfigError('%s: [cmake.%s]: part %s: without = '
                                  '[CMake directories]' % (where, name, k))
        if c.get('merge') and (not c.get('toolchain')
                               or c.get('fragment')):
            raise ConfigError('%s: [cmake.%s]: merge is for a NetBSD '
                              'target\'s Makefiles' % (where, name))
        if c.get('per_arch') and not c.get('merge'):
            raise ConfigError('%s: [cmake.%s]: per_arch goes with merge'
                              % (where, name))
        for k in c.get('per_arch', []):
            if os.path.isabs(k) or '..' in k.split('/') or not k:
                raise ConfigError('%s: [cmake.%s]: bad per_arch %s'
                                  % (where, name, k))
        for k in ('patches', 'made', 'leave'):
            for v in c.get(k, []):
                if os.path.isabs(v) or '..' in v.split('/') or not v:
                    raise ConfigError('%s: [cmake.%s]: bad %s %s'
                                      % (where, name, k, v))
            if c.get(k) and (not c.get('toolchain') or c.get('fragment')
                             or c.get('monorepo')
                             or k == 'made' and c.get('merge')):
                raise ConfigError('%s: [cmake.%s]: %s are for a NetBSD '
                                  'target\'s Makefiles, without monorepo, '
                                  'and made without merge'
                                  % (where, name, k))
        if bool(c.get('fragment')) != bool(c.get('prefix')):
            raise ConfigError('%s: [cmake.%s]: fragment and prefix go '
                              'together' % (where, name))
        if c.get('fragment'):
            f = c['fragment']
            if '/' in f or not f.endswith('.mk') or c.get('host') \
                    or len(c['targets']) != 1:
                raise ConfigError('%s: [cmake.%s]: a fragment is one '
                                  'target\'s, a NetBSD target\'s, in a '
                                  'file NAME.mk' % (where, name))
            if not re.fullmatch(r'[A-Z][A-Z0-9_]*', c['prefix']):
                raise ConfigError('%s: [cmake.%s]: bad prefix %s'
                                  % (where, name, c['prefix']))
        tpaths = c.get('target_paths', [])
        if not all(isinstance(n, str) and
                   re.fullmatch(r'[A-Za-z][A-Za-z0-9_]*', n) for n in tpaths):
            raise ConfigError('%s: [cmake.%s]: target_paths = [option '
                              'names]' % (where, name))
        for a in c['args']:
            # The install prefix and CMake's install directories
            # (GNUInstallDirs) are paths on the target, the
            # configuration's own, and so are the project's options
            # named in target_paths; others are the configuring
            # machine's.
            if ('=/' in a and not re.match(
                    r'-DCMAKE_INSTALL_(PREFIX|[A-Z]+DIR)=/', a)
                    and a[2:].partition('=')[0] not in tpaths)\
                    or a.startswith('/') or '/home/' in a:
                raise ConfigError('%s: [cmake.%s]: argument %s holds a path '
                                  'of the configuring machine'
                                  % (where, name, a))
        out[name] = CMakeConfig(name, c['source'], list(c['args']),
                                list(c['targets']), c['output'],
                                bool(c.get('host', False)),
                                dict(c.get('follow', {})),
                                dict(c.get('value', {})),
                                list(c.get('external', [])),
                                dict(c.get('includes', {})),
                                c.get('toolchain', ''),
                                dict(c.get('monorepo', {})),
                                c.get('fragment', ''), c.get('prefix', ''),
                                bool(c.get('top', False)),
                                list(c.get('native', [])),
                                bool(c.get('install', False)),
                                c.get('switch', ''),
                                {k: list(v['without']) for k, v in
                                 c.get('parts', {}).items()},
                                list(c.get('compat', [])),
                                bool(c.get('merge', False)),
                                list(c.get('per_arch', [])),
                                list(c.get('patches', [])),
                                list(c.get('made', [])),
                                list(c.get('leave', [])))
    return out


@dataclass
class MesonConfig:
    name: str
    source: str
    args: list
    targets: list
    output: str
    top: bool = False
    compiler: str = 'gcc'
    external: list = field(default_factory=list)
    include: list = field(default_factory=list)
    # {MK variable: {'flags': {on: off}, 'sources': [path, ...],
    # 'targets': [name, ...], 'files': [path, ...]}}
    switch: dict = field(default_factory=dict)
    crates: str = ''
    only: dict = field(default_factory=dict)
    without: list = field(default_factory=list)
    patches: list = field(default_factory=list)


_MESON_KEYS = {'source', 'args', 'targets', 'output', 'top', 'compiler',
               'external', 'include', 'switch', 'crates', 'only',
               'without', 'patches'}

# A switched flag is a word make and the shell pass as it is.
_SWITCH_FLAG = re.compile(r'-[DU][\w=+.,/-]+')


def _meson_switches(c, where, name):
    out = {}
    for var, sw in c.get('switch', {}).items():
        what = '%s: [meson.%s.switch.%s]' % (where, name, var)
        if not re.fullmatch(r'MK[A-Z0-9_]+', var):
            raise ConfigError('%s: not an MK variable' % what)
        if not isinstance(sw, dict) or set(sw) - {'flags', 'sources',
                                                  'targets', 'files'}:
            raise ConfigError('%s: flags, sources, targets and files'
                              % what)
        flags, sources = sw.get('flags', {}), sw.get('sources', [])
        targets, files = sw.get('targets', []), sw.get('files', [])
        if set(targets) - set(c['targets']):
            raise ConfigError('%s: not among the targets: %s' % (
                what, ' '.join(sorted(set(targets) - set(c['targets'])))))
        if not flags and not sources and not targets and not files:
            raise ConfigError('%s: switches nothing' % what)
        for on, off in flags.items():
            if not (_SWITCH_FLAG.fullmatch(on) and isinstance(off, str)
                    and (not off or _SWITCH_FLAG.fullmatch(off))) \
                    or on == off:
                raise ConfigError('%s: bad flags %s = %s' % (what, on, off))
        for s in sources + files:
            if os.path.isabs(s) or '..' in s.split('/'):
                raise ConfigError('%s: bad source %s' % (what, s))
        out[var] = {'flags': dict(flags), 'sources': list(sources),
                    'targets': list(targets), 'files': list(files)}
    flags = [f for sw in out.values() for f in sw['flags']]
    sources = [s for sw in out.values() for s in sw['sources']]
    rest = [x for sw in out.values() for x in sw['targets'] + sw['files']]
    for x in flags + sources + rest:
        if (flags + sources + rest).count(x) > 1:
            raise ConfigError('%s: [meson.%s]: %s follows two switches'
                              % (where, name, x))
    return out


def _meson_configs(conf, where):
    out = {}
    for name, c in conf.get('meson', {}).items():
        bad = set(c) - _MESON_KEYS
        missing = {'source', 'args', 'targets', 'output'} - set(c)
        if bad or missing:
            raise ConfigError('%s: [meson.%s]: %s' % (
                where, name, 'unknown ' + ' '.join(sorted(bad)) if bad
                else 'no ' + ' '.join(sorted(missing))))
        for k in ('source', 'output'):
            v = c[k]
            if os.path.isabs(v) or '..' in v.split('/'):
                raise ConfigError('%s: [meson.%s]: bad %s %s'
                                  % (where, name, k, v))
        for k in ('include', 'patches'):
            for v in c.get(k, []):
                if os.path.isabs(v) or '..' in v.split('/'):
                    raise ConfigError('%s: [meson.%s]: bad %s %s'
                                      % (where, name, k, v))
        if c.get('patches') and not c.get('crates'):
            raise ConfigError('%s: [meson.%s]: patches without crates'
                              % (where, name))
        for lib, users in c.get('only', {}).items():
            if not isinstance(users, list) or \
                    set(users) - set(c['targets']):
                raise ConfigError('%s: [meson.%s]: only: %s is for some of '
                                  'the targets' % (where, name, lib))
        v = c.get('crates', '')
        if os.path.isabs(v) or '..' in v.split('/'):
            raise ConfigError('%s: [meson.%s]: bad crates %s'
                              % (where, name, v))
        if c.get('compiler', 'gcc') not in ('gcc', 'clang'):
            raise ConfigError('%s: [meson.%s]: compiler is gcc or clang'
                              % (where, name))
        for a in c['args']:
            # meson's directory options are paths on the target, its
            # own (libdir) and a project's (Mesa's dri-drivers-path).
            if not a.startswith('-D') or '/home/' in a or (
                    '=/' in a and not re.match(
                        r'-D(prefix|[a-z_-]*(dir|-path))=/', a)):
                raise ConfigError('%s: [meson.%s]: argument %s is not an '
                                  'option or holds a path of the '
                                  'configuring machine' % (where, name, a))
        out[name] = MesonConfig(name, c['source'], list(c['args']),
                                list(c['targets']), c['output'],
                                bool(c.get('top', False)),
                                c.get('compiler', 'gcc'),
                                list(c.get('external', [])),
                                list(c.get('include', [])),
                                _meson_switches(c, where, name),
                                c.get('crates', ''),
                                dict(c.get('only', {})),
                                list(c.get('without', [])),
                                list(c.get('patches', [])))
    return out


class Project:

    def __init__(self, directory):
        self.dir = os.path.abspath(directory)
        self.conf_path = os.path.join(self.dir, 'import.conf')
        try:
            with open(self.conf_path, 'rb') as f:
                conf = tomllib.load(f)
        except FileNotFoundError:
            raise ConfigError('%s: no import.conf' % directory)
        except tomllib.TOMLDecodeError as e:
            raise ConfigError('%s: %s' % (self.conf_path, e))
        for key in ('name', 'title', 'dist', 'paths'):
            if key not in conf:
                raise ConfigError('%s: no %s' % (self.conf_path, key))
        self.conf = conf
        self.name = conf['name']
        self.title = conf['title']
        self.upstream = conf.get('upstream', '')
        self.tag = conf.get('tag')
        self.commit = conf.get('commit')
        # The vendor tag, when an import named its own (vendor import -t,
        # e.g. for a second import of the same upstream commit with more
        # files); otherwise <name>-<tag>.
        self.vendor_tag = conf.get('vendor_tag')
        self.dist = conf['dist']
        self.paths = list(conf['paths'].items())
        for up, local in self.paths:
            if (os.path.isabs(local) or '..' in local.split('/')
                    or os.path.isabs(up)):
                raise ConfigError('%s: bad path %s -> %s'
                                  % (self.conf_path, up, local))
        self.exclude = list(conf.get('exclude', []))
        for e in self.exclude:
            if os.path.isabs(e) or not any(
                    up == '.' or e == up
                    or e.startswith(up.rstrip('/') + '/')
                    for up, _ in self.paths):
                raise ConfigError('%s: exclude %s is under no [paths] entry'
                                  % (self.conf_path, e))
            if any(e.rstrip('/') == up.rstrip('/') for up, _ in self.paths):
                raise ConfigError('%s: exclude %s is a whole [paths] entry: '
                                  'remove the entry instead'
                                  % (self.conf_path, e))
        lic = conf.get('license', {})
        self.permissive = lic.get('permissive', DEFAULT_PERMISSIVE)
        allow = lic.get('allowlist')
        self.allowlist = os.path.join(self.dir, allow) if allow else None
        self.cmake = _cmake_configs(conf, self.conf_path)
        self.meson = _meson_configs(conf, self.conf_path)
        self.patched = _patched_configs(conf, self.conf_path)

    @property
    def dist_dir(self):
        return os.path.join(self.dir, self.dist)

    @property
    def branch(self):
        return 'vendor/' + self.name

    def tag_name(self, tag=None):
        if tag is None and self.vendor_tag:
            return self.vendor_tag
        return '%s-%s' % (self.name, tag or self.tag)

    def record(self, tag, commit, tag_name=None):
        """Set tag and commit in import.conf, keeping the rest as it is;
        and vendor_tag when TAG_NAME is not the default <name>-<tag>."""
        with open(self.conf_path) as f:
            text = f.read()
        if tag_name == '%s-%s' % (self.name, tag):
            tag_name = None
        text = re.sub(r'^vendor_tag\s*=.*\n', '', text, flags=re.M)
        keys = [('tag', tag), ('commit', commit)]
        if tag_name:
            keys.append(('vendor_tag', tag_name))
        for key, value in keys:
            line = '%s = "%s"' % (key, value)
            pat = re.compile(r'^%s\s*=.*$' % key, re.M)
            if pat.search(text):
                text = pat.sub(line, text, count=1)
            else:
                text = re.sub(r'^(dist\s*=.*)$', line + r'\n\1', text,
                              count=1, flags=re.M)
        with open(self.conf_path, 'w') as f:
            f.write(text)
        self.tag, self.commit, self.vendor_tag = tag, commit, tag_name
