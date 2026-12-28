"""Generate a project's build files from its description, or check
that the committed ones are what the generators make now.

For Kbuild drivers ([kbuild.drivers.*] in import.conf), each driver D
gets, for x86_64:
  - the generated part of D/files.D (after its hand-written head),
  - <sys>/modules/D/srcs.mk,
  - the wrappers in D/renamed/.

The lists are x86_64's, and serve each architecture in a driver's
arches: where Kbuild names other sources for one of them (a source
built only with a Kconfig symbol some architectures set, as
CONFIG_COMPAT on 64-bit ones or CONFIG_OF on Arm), the driver's ifdef
makes it build everywhere and compile to nothing where the symbol is
not set -- so the lists also take the ifdef sources only other
architectures name -- and generation fails on a difference ifdef does
not cover.  amdgpu serves
x86 only: on aarch64 its display code's floating-point files differ
(`vendor kbuild -a' shows the lists).

For NVIDIA's modules ([nvidia.modules.*]), each gets its srcs.mk; see
nvidiamk.py.
"""

import os

from . import kbuild, kernmk, nvidiamk

ARCH = 'x86_64'


def generator(project):
    return 'tools/import/vendor generate (%s %s)' % (project.name,
                                                     project.tag)


def kbuild_outputs(project, name, warn=None):
    """{path: text} for driver NAME, and the wrapper directory with its
    {name: text}; and the Target."""
    drv, t = kbuild.read(project, name, ARCH, warn=warn)
    have = {src.path for src in t.sources}
    for a in drv.arches:
        if a == ARCH:
            continue
        _, ta = kbuild.read(project, name, a, warn=warn)
        for src in ta.sources:
            if src.ifdef and src.path not in have:
                # Where the sorted lists would have it.
                i = next((i for i, o in enumerate(t.sources)
                          if drv.sort and o.path > src.path),
                         len(t.sources))
                t.sources.insert(i, src)
                have.add(src.path)
    wrapdir = name + '/renamed'
    lay = kernmk.Layout(os.path.relpath(project.dir, drv.sys),
                        project.dist, wrapdir, drv.flagmap)
    gen = generator(project)
    out = {drv.files: kernmk.splice(drv.files,
                                    kernmk.files_fragment(t, lay, gen), t),
           drv.srcs: kernmk.srcs_mk(t, lay, gen)}
    w = kernmk.wrappers(t, lay, 'tools/import/vendor generate',
                        'tools/import/nbimport/kbuild.py')
    return out, (os.path.join(project.dir, wrapdir), w), t


def _read(path):
    try:
        with open(path, encoding='utf-8') as f:
            return f.read()
    except FileNotFoundError:
        return None


def run(project, check=False, warn=None):
    """Write (or with CHECK, compare) every generated file.  Returns the
    paths that differ (CHECK) or changed, and the build files that are
    not permissive and the built sources that are neither permissive
    nor GPL, as (path, class, license)."""
    changed, notes = [], []
    bad = []
    for name in project.conf.get('kbuild', {}).get('drivers', {}):
        bad += kbuild.check_arches(project, name, warn)
    if bad:
        raise kbuild.KbuildError('\n'.join(bad))
    for name in project.conf.get('kbuild', {}).get('drivers', {}):
        out, (wdir, w), t = kbuild_outputs(project, name, warn)
        for path, text in out.items():
            if _read(path) != text:
                changed.append(path)
                if not check:
                    with open(path, 'w', encoding='utf-8') as f:
                        f.write(text)
        have = {}
        if os.path.isdir(wdir):
            have = {fn: _read(os.path.join(wdir, fn))
                    for fn in os.listdir(wdir) if fn.endswith('.c')}
        for fn in sorted(set(have) | set(w)):
            if have.get(fn) != w.get(fn):
                changed.append(os.path.join(wdir, fn))
        if not check and have != w:
            kernmk.write_wrappers(wdir, w)
        notes += [(os.path.join(project.dist, b.path), b.cls, b.license)
                  for b in t.buildfiles if b.cls != 'permissive']
        notes += [(os.path.join(project.dist, s.path), s.cls, s.license)
                  for s in t.sources if not s.skip and not s.replacement
                  and s.cls not in ('permissive', 'gpl', 'gpl-syscall-note')]
    for path, text in nvidiamk.outputs(project, generator(project)).items():
        if _read(path) != text:
            changed.append(path)
            if not check:
                with open(path, 'w', encoding='utf-8') as f:
                    f.write(text)
    return changed, notes
