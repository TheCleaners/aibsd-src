Contributing to aiBSD
=====================

aiBSD welcomes contributions however they were made, including with
AI assistance or by AI agents.  The same rules apply to every
contribution.

Send changes as pull requests against `trunk`.

What a change needs
-------------------

- **A test of the change itself.**  Add or extend a test under
  `tests/` (ATF, run by kyua) that exercises what you changed, and
  show that it fails without your change: a test that cannot fail
  proves nothing.  Say in the commit message what you ran and where
  (architecture, compiler).
- **Both compilers.**  aiBSD builds with GCC and with clang; code
  that depends on the compiler is checked with both.
- **The build stays clean.**  Set lists (`distrib/sets/lists`) list
  every installed file; `build.sh distribution` fails otherwise.
- **One topic per commit**, with a message that says what changed and
  why, in plain words.

How a change was written
------------------------

By hand, with an AI model's help, or entirely by one: that is your
choice, and you need not say so or attribute anything to a model.  A
change is judged on what it is: whether it is correct, tested and
clean on licence.

Licence and provenance
----------------------

- New files carry a BSD-2-Clause licence: a copyright line naming the
  author or "The aiBSD contributors", and
  `SPDX-License-Identifier: BSD-2-Clause`.  Files derived from others
  keep their original notices.
- Code taken from elsewhere (FreeBSD, OpenBSD, musl, LLVM, ...) must
  be under a licence compatible with the tree; name its source in the
  commit message.
- **No GPL code outside the places that allow it.**  The C library,
  the dynamic linker and the kernel outside the Linux DRM import are
  BSD-licensed and written from specifications and documented
  behaviour.  Do not copy or translate GPL or LGPL sources into them,
  and do not ask a model to do so.
- Imported upstream code under `dist/` directories stays unchanged;
  local fixes go into the surrounding build or glue files, or are
  reported to the upstream.

Reporting bugs to other projects
--------------------------------

Bugs you find in code aiBSD shares with NetBSD, FreeBSD, Linux or
other upstreams are worth reporting to them, but each project has its
own rules.  NetBSD in particular does not accept AI-generated patches
or bug reports: report to them only symptoms you observed yourself,
in your own words.  Check a project's policy before sending it
anything.
