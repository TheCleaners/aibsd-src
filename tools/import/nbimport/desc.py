"""The build description every reader writes and every emitter reads.

A reader runs an upstream build system and describes what it builds
as targets.  Paths are relative to the project's dist/ tree, so the
description does not depend on where the tree is checked out.

    Target      one thing upstream builds
      kind      'kmod' (kernel code: a NetBSD driver and its module);
                later readers add 'lib', 'prog', 'hosttool', 'headers'
      name      the NetBSD name: config(5) attribute and module name
      sources   [Source], in upstream's order
      cflags    flags for all its sources, in upstream's order:
                -I<dist-relative directory>, -D..., -W..., and any
                others upstream sets (an emitter takes what it knows)
      buildfiles  [BuildFile]: the upstream build files read to make
                this description, with their licenses

    Source      one compiled file
      path      dist-relative path of the upstream source
      name      the name the NetBSD build gives it: its basename, or a
                wrapper's name when the basename would clash
      flags     upstream's per-file compiler flags, as upstream has
                them (placeholders included; the emitter maps them)
      license   the license the file declares (license.license_of())
      cls       its class (license.Classifier.classify())

    BuildFile   path, license, cls, as for Source

A source is renamed when name differs from its path's basename; the
emitters build it through a wrapper that #includes the upstream file.
"""

from dataclasses import dataclass, field


@dataclass
class Source:
    path: str
    name: str
    flags: str = ''
    license: str = '-'
    cls: str = 'unknown'

    @property
    def renamed(self):
        return self.name != self.path.rsplit('/', 1)[-1]

    @property
    def permissive(self):
        return self.cls == 'permissive'


@dataclass
class BuildFile:
    path: str
    license: str = '-'
    cls: str = 'unknown'


@dataclass
class Target:
    kind: str
    name: str
    sources: list = field(default_factory=list)
    cflags: list = field(default_factory=list)
    buildfiles: list = field(default_factory=list)
