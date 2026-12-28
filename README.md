aiBSD
=====

aiBSD is a Unix-like operating system derived from
[NetBSD](https://www.NetBSD.org/).  It keeps NetBSD's kernel
architecture, userland, build system and binary interfaces, and
extends them toward a current desktop workstation (a modern AMD GPU
through amdgpu, a Wayland session, current CPUs at full speed and
power efficiency) and then a full developer platform (LLVM and GCC at
full strength, debuggers, sanitizers, profilers).

aiBSD is developed with AI assistance.  Every change is built and
tested on the change itself before it is committed.

How it differs from NetBSD
--------------------------

- **Large upstreams are imported unchanged.**  Linux's DRM, LLVM,
  GCC and Mesa sit in pristine `dist/` directories; their BSD make
  files are generated from the upstream's own build system.
- **Linux drivers underneath, NetBSD interfaces on top.**  Ported
  Linux code serves wscons, drvctl and devpubd, envsys and kqueue.
- **The core is fixed rather than worked around**, with tests, even
  where that departs from NetBSD.
- **Standards first.**  C23 and POSIX.1-2024 behaviour wins over
  inherited behaviour.
- **NetBSD's development is merged in regularly**; both trees move.

The [wiki](https://github.com/TheCleaners/aibsd-src/wiki) is a book
on how the system works, subsystem by subsystem, with the project's
roadmap and backlog.

Building
--------

You can cross-build aiBSD from most Unix-like systems, including
Linux.  To build for amd64, in the src directory:

    git submodule update --init
    ./build.sh -U -u -j4 -m amd64 -O ~/obj release

The submodules are linux-firmware, for the GPU drivers, and the
firmware of NVIDIA's open driver.  The X window system lives in a separate repository,
[aibsd-xsrc](https://github.com/TheCleaners/aibsd-xsrc).  See
[BUILDING](BUILDING) for `build.sh` itself and the wiki's
[Building](https://github.com/TheCleaners/aibsd-src/wiki/Building)
chapter for what aiBSD adds.

Testing
-------

On a running system:

    cd /usr/tests; atf-run | atf-report

or, in a system built with `MKKYUA=yes`, `kyua test`.

Contributing
------------

Contributions are welcome however they were made, AI-assisted or
AI-written included, with no attribution asked.  See
[CONTRIBUTING.md](CONTRIBUTING.md).

Report bugs found in aiBSD as
[issues](https://github.com/TheCleaners/aibsd-src/issues) here, not to
NetBSD's bug database, unless you have reproduced them on NetBSD
itself.  NetBSD does not accept
AI-generated patches or bug reports; please respect that when you
report anything to them.

Licence
-------

aiBSD is distributed under the BSD licences of its files, like
NetBSD.  Imported code keeps its own licence; GPL-only Linux DRM files
are built only behind the `MKDRM_GPL` switch.

NetBSD
------

aiBSD stands on NetBSD's work: the
[NetBSD Guide](https://www.NetBSD.org/docs/guide/en/) and the
[manual pages](https://man.NetBSD.org/) describe most of the system.
NetBSD's own README is kept as [README.NetBSD](README.NetBSD), and
its sources are at <https://github.com/NetBSD/src>.
