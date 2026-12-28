"""Components and presets: share/mk/bsd.components.mk.

Each imported project may declare its components in <project>/
components.toml, next to import.conf (find()); the presets every component can
belong to are listed in tools/import/presets.toml.  A component is a
build switch, an MK variable, owning coarse parts of a project:

    [MKDRM_AMDGPU]
    description = "amdgpu: ..."   one line, for listings
    needs   = ["MKDRM"]           components it needs (any project)
    presets = ["desktop"]         presets that include it
    modules = ["amdgpu"]          kernel modules it owns: their set-list
                                  entries carry its keyword (drm_amdgpu)
    follow  = ["MKAMDGPUFIRMWARE"]  MK switches that default to "no"
                                  when it is off (set explicitly, they
                                  stay as set) -- except where the
                                  standard kernel (KERNELS) compiles in
                                  one of its modules' drivers, which
                                  still needs them
    default = true                on when nothing selects (the default);
                                  false, off; or an MK variable
                                  ("MKX11"), whose value it takes: on
                                  when that is set to anything but
                                  "no" (it defaults to "no")

The generated bsd.components.mk holds the components, their transitive
needs and dependents, and the presets; <bsd.own.mk> reads it and
settles each component (explicit setting, else PRESET, else default),
then the closure: what an enabled component needs is turned on, and a
component that needs one set explicitly to "no" is off with it -- an
error if it was itself set explicitly to "yes".
"""

import os
import re
import subprocess
import tomllib

NAME = re.compile(r'MK[A-Z0-9_]+$')
FIELDS = {'description', 'needs', 'presets', 'modules', 'follow', 'default'}
OUTPUT = 'share/mk/bsd.components.mk'
PRESETS = 'tools/import/presets.toml'
SETLISTS = ('distrib/sets/lists/modules', 'distrib/sets/lists/debug')
# The standard kernel of each MACHINE_ARCH that has kernel modules a
# component owns: a driver compiled into it still needs its firmware
# when its module is off.  (MACHINE_ARCH, configuration.)
KERNELS = (('x86_64', 'sys/arch/amd64/conf/GENERIC'),
           ('i386', 'sys/arch/i386/conf/GENERIC'),
           ('aarch64', 'sys/arch/evbarm/conf/GENERIC64'))


class ComponentError(Exception):
    pass


class Component:

    def __init__(self, name, conf, source):
        bad = set(conf) - FIELDS
        if bad:
            raise ComponentError('%s: %s: unknown fields %s'
                                 % (source, name, ', '.join(sorted(bad))))
        if not NAME.match(name):
            raise ComponentError('%s: %s: a component is an MK variable '
                                 '(MK[A-Z0-9_]+)' % (source, name))
        if not conf.get('description'):
            raise ComponentError('%s: %s: no description' % (source, name))
        self.name = name
        self.source = source
        self.description = conf['description']
        self.needs = list(conf.get('needs', []))
        self.presets = list(conf.get('presets', []))
        self.modules = list(conf.get('modules', []))
        self.follow = list(conf.get('follow', []))
        d = conf.get('default', True)
        if isinstance(d, str) and not NAME.match(d):
            raise ComponentError('%s: %s: default %r is neither true, '
                                 'false nor an MK variable'
                                 % (source, name, d))
        self.default = d if isinstance(d, str) else bool(d)
        self.allneeds = []          # transitive, filled by close()
        self.neededby = []
        self.inkernel = []          # MACHINE_ARCHes, by in_kernels()

    @property
    def keyword(self):
        """Its set-list keyword, as distrib/sets derives keywords from MK
        variables."""
        return self.name[2:].lower()


def find(root):
    """The components.toml files of the tree at ROOT, sorted: next to an
    import.conf, or to the build files of a project whose sources and
    import.conf are in xsrc."""
    out = subprocess.run(['git', 'ls-files', '-co', '--exclude-standard',
                          '--', ':(glob)**/components.toml'],
                         cwd=root, capture_output=True, text=True, check=True)
    return sorted(p for p in out.stdout.split()
                  if os.path.exists(os.path.join(root, os.path.dirname(p),
                                                 'import.conf'))
                  or p.startswith('external/mit/xorg/lib/'))


def load(root, files=None):
    """(components by name, presets {name: description}) of the tree."""
    with open(os.path.join(root, PRESETS), 'rb') as f:
        presets = {k: v['description'] for k, v in tomllib.load(f).items()}
    comps = {}
    for rel in files if files is not None else find(root):
        with open(os.path.join(root, rel), 'rb') as f:
            conf = tomllib.load(f)
        for name, c in conf.items():
            if name in comps:
                raise ComponentError('%s: %s: also declared in %s'
                                     % (rel, name, comps[name].source))
            comps[name] = Component(name, c, rel)
    for c in comps.values():
        for n in c.needs:
            if n not in comps:
                raise ComponentError('%s: %s needs %s, which is no component'
                                     % (c.source, c.name, n))
        for p in c.presets:
            if p not in presets:
                raise ComponentError('%s: %s: no preset %s in %s'
                                     % (c.source, c.name, p, PRESETS))
        for v in c.follow:
            if v in comps:
                raise ComponentError('%s: %s follows %s, a component: say '
                                     'needs instead' % (c.source, c.name, v))
    close(comps)
    in_kernels(root, comps)
    return comps, presets


def in_kernels(root, comps):
    """Note, for each component with switches following it, the
    MACHINE_ARCHes whose standard kernel compiles in one of its modules'
    drivers (a `driver* at' line): there its switches do not follow it,
    since the kernel needs what they install (a driver's firmware)."""
    for c in comps.values():
        if not c.follow:
            continue
        pat = re.compile(r'^\s*(%s)\*?\s+at\s' % '|'.join(
            re.escape(m) for m in c.modules))
        for arch, conf in KERNELS:
            with open(os.path.join(root, conf)) as f:
                if any(pat.match(line) for line in f):
                    c.inkernel.append(arch)


def close(comps):
    """Fill in each component's transitive needs and dependents; refuse
    cycles.  A component needed by one in a preset is in it too."""
    def walk(c, path):
        if c.name in path:
            raise ComponentError('components need each other: %s'
                                 % ' -> '.join(path + [c.name]))
        out = []
        for n in c.needs:
            for m in [n] + walk(comps[n], path + [c.name]):
                if m not in out:
                    out.append(m)
        return out
    for c in comps.values():
        c.allneeds = sorted(walk(c, []))
    for c in comps.values():
        # <bsd.own.mk> reads a default before the closure settles the
        # components, so it may not follow one.
        if isinstance(c.default, str) and c.default in comps:
            raise ComponentError('%s: %s: default follows %s, a component'
                                 % (c.source, c.name, c.default))
    for c in comps.values():
        c.neededby = sorted(d.name for d in comps.values()
                            if c.name in d.allneeds)
    for c in comps.values():
        for n in c.allneeds:
            for p in c.presets:
                if p not in comps[n].presets:
                    raise ComponentError(
                        '%s: %s is in preset %s, but %s, which it needs, '
                        'is not' % (c.source, c.name, p, n))


def _default(d):
    if isinstance(d, str):
        # Its value as set, before <bsd.own.mk> defaults it ("no").
        return '${"${%s:Uno}" != "no":?yes:no}' % d
    return 'yes' if d else 'no'


def makefile(comps, presets):
    """The text of bsd.components.mk."""
    srcs = sorted({c.source for c in comps.values()})
    names = sorted(comps)
    out = ['#\t$NetBSD$',
           '#',
           '# Generated by tools/import/vendor components from',
           *['#\t%s' % s for s in srcs],
           '# and %s.  Do not edit: change those and generate again.' % PRESETS,
           '# <bsd.own.mk> settles the components from these; see',
           '# mk.conf(5), PRESET.',
           '',
           '_COMPONENTS=\t%s' % ' '.join(names),
           '_PRESETS=\t%s' % ' '.join(sorted(presets))]
    for p in sorted(presets):
        out += ['', '_PRESET_DESC.%s=\t%s' % (p, presets[p]),
                '_PRESET.%s=\t%s' % (p, ' '.join(
                    n for n in names if p in comps[n].presets))]
    for n in names:
        c = comps[n]
        out += ['', '_COMPONENT_DESC.%s=\t%s' % (n, c.description),
                '_COMPONENT_DEFAULT.%s=\t%s' % (n, _default(c.default))]
        for var, val in (('NEEDS', c.allneeds), ('NEEDEDBY', c.neededby),
                         ('FOLLOW', c.follow),
                         ('INKERNEL', c.inkernel)):
            if val:
                out.append('_COMPONENT_%s.%s=\t%s' % (var, n, ' '.join(val)))
    return '\n'.join(out) + '\n'


def check_setlists(root, comps):
    """Problems with the set-list entries of the components' modules:
    each entry of an owned module must carry its component's keyword,
    and no other entry may."""
    owner = {m: c for c in comps.values() for m in c.modules}
    problems = []
    pat = re.compile(r'^\./(?:usr/libdata/debug/)?@MODULEDIR@/([^/\s]+)')
    for d in SETLISTS:
        for fn in sorted(os.listdir(os.path.join(root, d))):
            path = os.path.join(d, fn)
            with open(os.path.join(root, path)) as f:
                for i, line in enumerate(f, 1):
                    m = pat.match(line)
                    if not m or line.startswith('#'):
                        continue
                    fields = line.split()
                    kws = fields[2].split(',') if len(fields) > 2 else []
                    if 'obsolete' in kws:
                        continue
                    c = owner.get(m[1])
                    for o in comps.values():
                        if o is not c and o.keyword in kws and o.modules:
                            problems.append('%s:%d: %s carries %s, but is no '
                                            'module of %s' % (path, i, m[1],
                                                              o.keyword,
                                                              o.name))
                    if c is not None and c.keyword not in kws:
                        problems.append('%s:%d: %s lacks keyword %s (%s)'
                                        % (path, i, m[1], c.keyword, c.name))
    return problems
