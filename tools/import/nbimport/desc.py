"""The build description every reader writes and every emitter reads.

A reader runs an upstream build system and describes what it builds
as targets.  Paths are relative to the project's dist/ tree, so the
description does not depend on where the tree is checked out.

    Target      one thing upstream builds
      kind      'kmod' (kernel code: a NetBSD driver and its module);
                'lib', 'prog' (the CMake and meson readers; a host
                library or program is one emitted with -H)
      name      the NetBSD name: config(5) attribute and module name
      style     how the emitters treat it ('driver', or 'drm' for code
                NetBSD keeps closer to its own build: kernmk.py)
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
      skip      if set, why it is not built (listed for the record)
      missing   upstream lists it but there is no such file
      replacement  project-relative path of a NetBSD file built
                in its place; wrapper if that file #includes it
      fallback  project-relative path of a GPL-free file a build
                without GPL code uses in its place

    For a 'lib' or 'prog' (the CMake and meson readers):
      langflags {set: flags}: named flag sets, the whole compile
                group, -D and -I included; per language the usual set
                is named after it (C, CXX, ASM), others C_2,
                ...; -I and -isystem paths are source-root relative,
                @K/<dir> for kept configured files, @O/<dir> for built
                ones
      libs      libraries of the same build it links with, by name, in
                link order (repeated where upstream repeats them)
      libkinds  {name: 'a' or 'so'}: which of the two upstream linked
      whole     archives among libs linked whole (--whole-archive):
                every member, as a shared library made of archives
                (libLLVM) needs
      syslibs   system libraries (-l<name>)
      ldflags   other link flags
      linklang  the language whose driver links it (C, CXX)
      static, shared, shlib_major, shlib_minor, shlib_teeny
      kept      build-tree files kept with the import (configured)
      built     build-tree files a build-time command makes
      rules     [Rule]: the commands that make them
      upstream_targets  the upstream build's targets it came from
      made      built files that rules of the output's hand-written
                Makefile.inc make (import.conf's made)
      importgen {kept file: command}: kept files a command made at
                import time (a Python generator build.sh cannot run)

    For a 'lib' or 'prog', Source.lang is the source's language,
    Source.group its flag set, Source.flags (a list) flags it has
    beyond those, Source.owner the CMake target (an object library,
    perhaps) that compiles it; sources are in link order.

    Rule        a build-time command (the CMake and meson readers)
      outputs   build-tree paths it makes
      tool      the program it runs: a 'prog' target of the same build
      cwd       build-tree directory it runs in
      args      its arguments; @S/<path> is in the source tree,
                @B/<path> in the build tree, others as they are
      inputs    @S/ and @B/ paths it reads (from the build's deps log)

    Crate       one Rust crate (the meson reader); the crates of a
                build are the `crates' of one Target of kind 'rust'
      id        its name in the build, the crate's own or, for the
                build host's one of two of a name, host-<name>
      name      the crate's name
      type      'rlib', 'staticlib' or 'proc-macro'
      host      compiled for the build host (procedural macros, and
                what they link)
      root      its first source: source-root relative, @C/<path> in
                the directory of imported crates, @K/<path> kept,
                @F/<path> among files
      files     {path: source} laid out in one directory for the
                compile (meson's structured sources), the source
                written as root is
      edition, opt (the optimization level), lints (--cap-lints)
      flags     other rustc flags (--cfg, lints)
      deps      ids of the crates it uses
      kept      build-tree files it reads, as for a library

    A library's rustlibs are those of its libs that are staticlib
    crates.

    BuildFile   path, license, cls, as for Source

A source is renamed when name differs from its path's basename; the
emitters build it through a wrapper that #includes the upstream file.
A source with ifdef (a Kconfig symbol) is wrapped too, the #include
inside #ifdef ifdef: built only where the configuration has it.
"""

from dataclasses import dataclass, field


@dataclass
class Source:
    path: str
    name: str
    flags: str = ''
    license: str = '-'
    cls: str = 'unknown'
    lang: str = ''
    group: str = ''
    owner: str = ''
    skip: str = ''
    missing: bool = False
    replacement: str = ''
    wrapper: bool = False
    # Built only where this Kconfig symbol is defined (a wrapper).
    ifdef: str = ''
    fallback: str = ''
    # In the static library only (a library it carries, cmake._merge).
    static_only: bool = False

    @property
    def renamed(self):
        return self.name != self.path.rsplit('/', 1)[-1]

    @property
    def wrapped(self):
        """Built through a generated wrapper: renamed, or conditional."""
        return self.renamed or bool(self.ifdef)

    @property
    def permissive(self):
        return self.cls == 'permissive'


@dataclass
class Rule:
    outputs: list
    tool: str
    cwd: str
    args: list
    inputs: list = field(default_factory=list)


@dataclass
class Crate:
    id: str
    name: str
    type: str
    host: bool
    root: str
    edition: str
    opt: str = ''
    lints: str = ''
    flags: list = field(default_factory=list)
    deps: list = field(default_factory=list)
    kept: list = field(default_factory=list)
    files: dict = field(default_factory=dict)


@dataclass
class BuildFile:
    path: str
    license: str = '-'
    cls: str = 'unknown'


@dataclass
class Target:
    kind: str
    name: str
    style: str = 'driver'
    sources: list = field(default_factory=list)
    cflags: list = field(default_factory=list)
    buildfiles: list = field(default_factory=list)
    # Libraries and programs (the CMake and meson readers):
    langflags: dict = field(default_factory=dict)
    libs: list = field(default_factory=list)
    syslibs: list = field(default_factory=list)
    ldflags: list = field(default_factory=list)
    linklang: str = ''
    static: bool = False
    shared: bool = False
    shlib_major: str = ''
    shlib_minor: str = ''
    shlib_teeny: str = ''
    unversioned: bool = False
    # A shared object loaded by its name (dlopen), not linked: named
    # without lib (Mesa's dri_gbm.so; LIBISMODULE).
    module: bool = False
    dirsuffix: str = ''
    libkinds: dict = field(default_factory=dict)
    whole: list = field(default_factory=list)
    # A static library that holds other archives' objects (meson's
    # link_whole of static libraries): those libraries, by name, which
    # whatever links it links after it (the reader adds them).
    carries: list = field(default_factory=list)
    # The crates of a 'rust' target; the libs that are crates.
    crates: list = field(default_factory=list)
    rustlibs: list = field(default_factory=list)
    kept: list = field(default_factory=list)
    built: list = field(default_factory=list)
    rules: list = field(default_factory=list)
    upstream_targets: list = field(default_factory=list)
    # A shared library whose link name is a linker script: what it
    # links besides the library itself (libc++: ['-lc++abi']).
    ldscript: list = field(default_factory=list)
    made: list = field(default_factory=list)
    importgen: dict = field(default_factory=dict)
    # Installed files ('files' targets: clang's resource headers):
    # (path under the install prefix, '@S/<source path>' or '@B/<built
    # file>').
    files: list = field(default_factory=list)
    # Where upstream installs it (an import read with an install
    # prefix): the directory under the prefix ('' when upstream does
    # not install it: a library only what is installed links, private
    # to the build); the installed file's name; every name upstream
    # installs it by, its links' included; the links [(name, what it
    # points at)], in that directory.  A files target: its paths
    # installed as programs.
    # The CMake directories it comes from (under the build tree): the
    # one its target is defined in; a files target's install scripts'.
    upstream_dirs: list = field(default_factory=list)
    installdir: str = ''
    installname: str = ''
    installnames: list = field(default_factory=list)
    links: list = field(default_factory=list)
    private: bool = False
    programs: list = field(default_factory=list)
