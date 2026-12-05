"""Generate a project's build files from its description, or check
that the committed ones are what the generators make now.

For Kbuild drivers ([kbuild.drivers.*] in import.conf), each driver D
gets, for x86_64 (the lists other architectures use are the same or
are chosen by the makefiles that include them):
  - the generated part of D/files.D (after its hand-written head),
  - <sys>/modules/D/srcs.mk,
  - the wrappers in D/renamed/.
"""

import os

from . import kbuild, kernmk

ARCH = 'x86_64'


def generator(project):
    return 'tools/import/vendor generate (%s %s)' % (project.name,
                                                     project.tag)


def kbuild_outputs(project, name, warn=None):
    """{path: text} for driver NAME, and the wrapper directory with its
    {name: text}; and the Target."""
    drv, t = kbuild.read(project, name, ARCH, warn=warn)
    wrapdir = name + '/renamed'
    lay = kernmk.Layout(os.path.relpath(project.dir, drv.sys),
                        project.dist, wrapdir, drv.flagmap)
    gen = generator(project)
    files = os.path.join(project.dir, name, 'files.' + name)
    srcs = os.path.join(drv.sys, 'modules', name, 'srcs.mk')
    out = {files: kernmk.splice(files, kernmk.files_fragment(t, lay, gen)),
           srcs: kernmk.srcs_mk(t, lay, gen)}
    w = kernmk.wrappers(t, lay, 'tools/import/vendor generate',
                        'tools/import/nbimport/kbuild.py')
    return out, (os.path.join(project.dir, wrapdir), w), t


def _read(path):
    try:
        with open(path) as f:
            return f.read()
    except FileNotFoundError:
        return None


def run(project, check=False, warn=None):
    """Write (or with CHECK, compare) every generated file.  Returns the
    paths that differ (CHECK) or changed, and the build files that are
    not permissive, as (path, class, license)."""
    changed, notes = [], []
    for name in project.conf.get('kbuild', {}).get('drivers', {}):
        out, (wdir, w), t = kbuild_outputs(project, name, warn)
        for path, text in out.items():
            if _read(path) != text:
                changed.append(path)
                if not check:
                    with open(path, 'w') as f:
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
    return changed, notes
