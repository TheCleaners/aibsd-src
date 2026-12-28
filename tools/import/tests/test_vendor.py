"""Tests for the vendor import machinery, on small throwaway repositories.

    python3 -m unittest discover -s tools/import/tests
"""

import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from nbimport import dist, license                      # noqa: E402
from nbimport.config import (ConfigError, DEFAULT_PERMISSIVE,  # noqa: E402
                             Project)
from nbimport.gitrepo import GitError, Repo             # noqa: E402

VENDOR = os.path.join(os.path.dirname(HERE), 'vendor')

ENV = dict(os.environ, GIT_AUTHOR_NAME='t', GIT_AUTHOR_EMAIL='t@t',
           GIT_COMMITTER_NAME='t', GIT_COMMITTER_EMAIL='t@t',
           GIT_CONFIG_GLOBAL='/dev/null', GIT_CONFIG_SYSTEM='/dev/null')
os.environ.update(ENV)


def git(path, *args):
    return subprocess.run(['git', '-C', path] + list(args), check=True,
                          capture_output=True, text=True).stdout


def write(path, data, mode=0o644):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)
    os.chmod(path, mode)


CONF = '''name = "up"
title = "up from Upstream"
dist = "dist"

[paths]
"src/lib" = "lib"
"include/one.h" = "include/one.h"
'''


class Fixture(unittest.TestCase):
    """An upstream repository with tags v1 and v2, and a tree with a
    project directory, a vendor branch and a trunk."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = self.tmp.name
        self.up = os.path.join(t, 'up')
        os.makedirs(self.up)
        git(self.up, 'init', '-q', '-b', 'main')
        write(self.up + '/src/lib/a.c', b'int a;\n')
        write(self.up + '/src/lib/sub/run.sh', b'#!/bin/sh\n', 0o755)
        os.symlink('a.c', self.up + '/src/lib/link.c')
        write(self.up + '/include/one.h', b'/* one */\n')
        write(self.up + '/include/two.h', b'/* not imported */\n')
        write(self.up + '/README', b'not imported\n')
        git(self.up, 'add', '-A')
        git(self.up, 'commit', '-q', '-m', 'v1')
        git(self.up, 'tag', 'v1')
        write(self.up + '/src/lib/a.c', b'int a = 2;\n')
        os.remove(self.up + '/src/lib/sub/run.sh')
        write(self.up + '/src/lib/b.c', b'int b;\n')
        git(self.up, 'add', '-A')
        git(self.up, 'commit', '-q', '-m', 'v2')
        git(self.up, 'tag', 'v2')

        self.tree = os.path.join(t, 'tree')
        self.proj = os.path.join(self.tree, 'ext', 'up')
        os.makedirs(self.proj)
        git(self.tree, 'init', '-q', '-b', 'trunk')
        write(self.tree + '/other', b'other\n')
        write(self.proj + '/import.conf', CONF.encode())
        git(self.tree, 'add', '-A')
        git(self.tree, 'commit', '-q', '-m', 'base')
        git(self.tree, 'branch', 'vendor/up')

    def tearDown(self):
        self.tmp.cleanup()

    def project(self):
        return Project(self.proj)

    def do_import(self, tag, **kw):
        return dist.import_tag(self.project(), Repo(self.tree), Repo(self.up),
                               tag, **kw)

    def merge(self, tag):
        git(self.tree, 'merge', '-q', '--no-ff', '-m', 'merge', tag)


class TestPatched(Fixture):
    """What the patches make of dist/ is kept, and checked."""

    PATCH = b'''--- a/lib/a.c
+++ b/lib/a.c
@@ -1 +1 @@
-int a;
+int a = 1;
'''

    def setUp(self):
        super().setUp()
        self.do_import('v1')
        self.merge('up-v1')
        write(self.proj + '/import.conf', CONF.replace(
            'dist = "dist"\n', 'dist = "dist"\ntag = "v1"\n').encode() + b'''
[cmake.t]
source = "."
output = "gen"
toolchain = "netbsd.cmake"
args = []
targets = []
patches = ["a.patch"]
''')
        write(self.proj + '/a.patch', self.PATCH)
        write(self.proj + '/gen/patched/lib/a.c', b'int a = 1;\n')

    def verify(self):
        r = subprocess.run([sys.executable, VENDOR, 'verify', self.proj],
                           capture_output=True, text=True, cwd=self.tree)
        return r.returncode, r.stdout

    def test_same(self):
        rc, out = self.verify()
        self.assertEqual(rc, 0, out)

    def test_kept_file_edited(self):
        write(self.proj + '/gen/patched/lib/a.c', b'int a = 3;\n')
        rc, out = self.verify()
        self.assertEqual(rc, 1)
        self.assertIn('not dist/ with the patches\tgen/patched/lib/a.c', out)

    def test_dist_changed_under_the_patch(self):
        # Where the patch still applies, as after an import.
        write(self.proj + '/dist/lib/a.c', b'int a;\nint more;\n')
        rc, out = self.verify()
        self.assertEqual(rc, 1)
        self.assertIn('gen/patched/lib/a.c', out)

    def test_dist_changed_where_patched(self):
        write(self.proj + '/dist/lib/a.c', b'long a;\n')
        rc, out = self.verify()
        self.assertEqual(rc, 1)
        self.assertIn('patches of t do not apply', out)

    def test_by_hand(self):
        conf = open(self.proj + '/import.conf').read().split('[cmake.t]')[0]
        write(self.proj + '/import.conf', (conf + '[patched.t]\n'
              'output = "gen"\npatches = ["a.patch"]\n').encode())
        write(self.proj + '/gen/patched/lib/old.c', b'')
        rc, out = self.verify()
        self.assertEqual(rc, 1)
        subprocess.run([sys.executable, VENDOR, 'patched', self.proj],
                       check=True, capture_output=True, cwd=self.tree)
        rc, out = self.verify()
        self.assertEqual(rc, 0, out)
        with open(self.proj + '/gen/patched.mk') as f:
            self.assertIn('PATCHED_FILES=\tlib/a.c\n', f.read())

    def test_no_patch_makes_it(self):
        write(self.proj + '/gen/patched/lib/b.c', b'')
        rc, out = self.verify()
        self.assertEqual(rc, 1)
        self.assertIn('no patch makes\tgen/patched/lib/b.c', out)


class TestImport(Fixture):

    def test_import_is_upstream_bytes(self):
        commit, upstream = self.do_import('v1')
        self.assertEqual(upstream, git(self.up, 'rev-parse', 'v1').strip())
        ls = git(self.tree, 'ls-tree', '-r', commit, 'ext/up/dist')
        up = git(self.up, 'ls-tree', '-r', 'v1', 'src/lib')
        # Same object ids and modes as upstream, file for file.
        self.assertEqual(
            sorted(line.split('\t')[0] for line in ls.splitlines()),
            sorted([line.split('\t')[0] for line in up.splitlines()]
                   + [git(self.up, 'ls-tree', 'v1', 'include/one.h')
                      .split('\t')[0]]))
        self.assertIn('120000', ls)
        self.assertIn('100755', ls)
        self.assertNotIn('two.h', ls)
        self.assertNotIn('README', ls)
        self.assertEqual(git(self.tree, 'rev-parse', 'up-v1').strip(), commit)

    def test_exclude(self):
        conf = CONF.replace('dist = "dist"\n',
                            'dist = "dist"\nexclude = ["src/lib/sub"]\n')
        write(self.proj + '/import.conf', conf.encode())
        commit, upstream = self.do_import('v1')
        self.project().record('v1', upstream)
        ls = git(self.tree, 'ls-tree', '-r', '--name-only', commit,
                 'ext/up/dist')
        self.assertIn('ext/up/dist/lib/a.c', ls)
        self.assertNotIn('run.sh', ls)
        self.merge('up-v1')
        self.assertEqual(dist.verify(self.project(), Repo(self.tree)), [])
        self.assertEqual(dist.verify(self.project(), Repo(self.tree),
                                     src=Repo(self.up)), [])

    def test_whole_tree(self):
        head = CONF[:CONF.index('[paths]')]
        rest = CONF[CONF.index('[paths]'):]
        rest = '[paths]\n"." = "."\n' + (
            '\n' + rest[rest.index('[license]'):] if '[license]' in rest
            else '')
        conf = head.replace('dist = "dist"\n',
                            'dist = "dist"\nexclude = ["src/lib/sub"]\n')
        write(self.proj + '/import.conf', (conf + rest).encode())
        commit, upstream = self.do_import('v1')
        self.project().record('v1', upstream)
        ls = git(self.tree, 'ls-tree', '-r', commit + ':ext/up/dist')
        up = git(self.up, 'ls-tree', '-r', 'v1')
        self.assertEqual(ls.splitlines(), [
            line for line in up.splitlines()
            if not line.split('\t')[1].startswith('src/lib/sub/')])
        self.assertIn('\tREADME', ls)
        self.merge('up-v1')
        self.assertEqual(dist.verify(self.project(), Repo(self.tree)), [])
        self.assertEqual(dist.verify(self.project(), Repo(self.tree),
                                     src=Repo(self.up)), [])

    def test_import_changes_only_dist(self):
        self.do_import('v1')
        changed = git(self.tree, 'diff', '--name-only', 'trunk', 'vendor/up')
        for name in changed.split():
            self.assertTrue(name.startswith('ext/up/dist/'), name)

    def test_import_leaves_worktree_alone(self):
        write(self.tree + '/other', b'work in progress\n')
        self.do_import('v1')
        self.assertEqual(git(self.tree, 'branch', '--show-current').strip(),
                         'trunk')
        self.assertIn(' M other', git(self.tree, 'status', '--short'))
        self.assertFalse(os.path.exists(self.proj + '/dist'))

    def test_second_import_removes_old_files(self):
        self.do_import('v1')
        commit, _ = self.do_import('v2')
        ls = git(self.tree, 'ls-tree', '-r', '--name-only', commit,
                 'ext/up/dist')
        self.assertIn('ext/up/dist/lib/b.c', ls)
        self.assertNotIn('run.sh', ls)

    def test_refuses_existing_tag(self):
        self.do_import('v1')
        with self.assertRaises(GitError):
            self.do_import('v1')

    def test_refuses_missing_branch(self):
        git(self.tree, 'branch', '-D', 'vendor/up')
        with self.assertRaises(GitError):
            self.do_import('v1')

    def test_refuses_missing_path(self):
        with open(self.proj + '/import.conf', 'a') as f:
            f.write('"no/such" = "x"\n')
        with self.assertRaises(GitError):
            self.do_import('v1')

    def test_record(self):
        p = self.project()
        p.record('v2', 'abc')
        p.record('v3', 'def')
        q = self.project()
        self.assertEqual((q.tag, q.commit), ('v3', 'def'))
        with open(self.proj + '/import.conf') as f:
            self.assertIn('"src/lib" = "lib"', f.read())


class TestVerify(Fixture):

    def setUp(self):
        super().setUp()
        self.do_import('v1')
        self.merge('up-v1')
        self.project().record('v1', git(self.up, 'rev-parse', 'v1').strip())

    def verify(self, **kw):
        return dist.verify(self.project(), Repo(self.tree), **kw)

    def test_vendor_tag(self):
        # A second import of the same upstream tag under its own tag
        # name, with one more file: verify compares against that tag.
        with open(self.proj + '/import.conf', 'a') as f:
            f.write('"include/two.h" = "include/two.h"\n')
        self.do_import('v1', tag_name='up-v1-more')
        self.merge('up-v1-more')
        p = self.project()
        p.record('v1', p.commit, 'up-v1-more')
        q = self.project()
        self.assertEqual(q.tag_name(), 'up-v1-more')
        self.assertEqual(q.tag_name('v2'), 'up-v2')
        self.assertEqual(self.verify(), [])
        # recording the default name drops vendor_tag again
        q.record('v1', q.commit, 'up-v1')
        self.assertIsNone(self.project().vendor_tag)
        self.assertNotEqual(self.verify(), [])

    def test_clean(self):
        self.assertEqual(self.verify(), [])
        self.assertEqual(self.verify(src=Repo(self.up)), [])

    def test_changed(self):
        write(self.proj + '/dist/lib/a.c', b'int a; /* local */\n')
        self.assertEqual(self.verify(), ['changed\tlib/a.c'])

    def test_missing_and_extra(self):
        os.remove(self.proj + '/dist/include/one.h')
        write(self.proj + '/dist/lib/new.c', b'\n')
        self.assertEqual(self.verify(),
                         ['missing\tinclude/one.h', 'extra\tlib/new.c'])

    def test_mode(self):
        os.chmod(self.proj + '/dist/lib/a.c', 0o755)
        self.assertEqual(self.verify(),
                         ['mode 100755, not 100644\tlib/a.c'])

    def test_symlink_target(self):
        os.remove(self.proj + '/dist/lib/link.c')
        os.symlink('sub/run.sh', self.proj + '/dist/lib/link.c')
        self.assertEqual(self.verify(), ['changed\tlib/link.c'])

    def test_upstream_differs(self):
        self.project().record('v2', git(self.up, 'rev-parse', 'v2').strip())
        diffs = self.verify(src=Repo(self.up))
        self.assertIn('missing\tlib/b.c', diffs)
        self.assertIn('extra\tlib/sub/run.sh', diffs)

    def test_cli_exit_status(self):
        ok = subprocess.run([VENDOR, 'verify', self.proj],
                            capture_output=True, text=True)
        self.assertEqual(ok.returncode, 0, ok.stderr)
        write(self.proj + '/dist/lib/a.c', b'changed\n')
        bad = subprocess.run([VENDOR, 'verify', self.proj],
                             capture_output=True, text=True)
        self.assertEqual(bad.returncode, 1)
        self.assertIn('changed\tlib/a.c', bad.stdout)


class TestConfig(unittest.TestCase):

    def conf(self, text):
        d = tempfile.mkdtemp()
        self.addCleanup(lambda: subprocess.run(['rm', '-rf', d]))
        with open(d + '/import.conf', 'w') as f:
            f.write(text)
        return Project(d)

    def test_rejects_escaping_paths(self):
        with self.assertRaises(ConfigError):
            self.conf(CONF.replace('"lib"', '"../lib"'))
        with self.assertRaises(ConfigError):
            self.conf(CONF.replace('"lib"', '"/lib"'))

    def test_exclude_must_be_imported(self):
        with self.assertRaises(ConfigError):
            self.conf(CONF.replace('dist = "dist"\n',
                                   'dist = "dist"\nexclude = ["docs"]\n'))
        for whole in ('src/lib', 'include/one.h'):
            with self.assertRaises(ConfigError):
                self.conf(CONF.replace(
                    'dist = "dist"\n',
                    'dist = "dist"\nexclude = ["%s"]\n' % whole))

    def test_cmake_config(self):
        p = self.conf(CONF + """
[cmake.host]
source = "llvm"
args = ["-DLLVM_ENABLE_PROJECTS=clang", "-DCMAKE_C_COMPILER=gcc"]
targets = ["clang"]
output = "host"
host = true
follow = { HAVE_BACKTRACE = "_Backtrace_SYM_FOUND" }
value = { LLVM_DEFAULT_TARGET_TRIPLE = "${MACHINE_GNU_PLATFORM}" }
external = ["z"]
""")
        c = p.cmake['host']
        self.assertEqual((c.source, c.targets, c.output, c.host, c.external),
                         ('llvm', ['clang'], 'host', True, ['z']))
        self.assertEqual(c.follow, {'HAVE_BACKTRACE': '_Backtrace_SYM_FOUND'})
        self.assertEqual(self.conf(CONF).cmake, {})
        base = '\n[cmake.h]\nsource = "llvm"\ntargets = []\noutput = "o"\n'
        for bad in ('args = ["-DCMAKE_C_COMPILER=/usr/bin/gcc"]\n',
                    'args = ["-DX=1"]\nbogus = 1\n',
                    'args = []\n'.replace('args = []\n', '')):
            with self.assertRaises(ConfigError):
                self.conf(CONF + base + bad)
        with self.assertRaises(ConfigError):
            self.conf(CONF + base.replace('"o"', '"../o"') + 'args = []\n')

    def test_meson_config(self):
        p = self.conf(CONF + """
[meson.target]
source = "."
args = ["-Dprefix=/usr/X11R7", "-Dgallium-drivers=softpipe",
        "-Ddri-drivers-path=/usr/X11R7/lib/modules/dri"]
targets = ["GL"]
output = "external/mit/xorg/lib/mesa"
top = true
""")
        c = p.meson['target']
        self.assertEqual((c.source, c.targets, c.top, c.compiler),
                         ('.', ['GL'], True, 'gcc'))
        self.assertEqual(self.conf(CONF).meson, {})
        base = '\n[meson.t]\nsource = "."\ntargets = []\noutput = "o"\n'
        for bad in ('args = ["-Dpkg_config_path=/home/x/lib"]\n',
                    # meson's search paths are the configuring machine's.
                    'args = ["-Dpkg_config_path=/opt/x/lib"]\n',
                    'args = ["--cross-file=x"]\n',
                    'args = []\ncompiler = "icc"\n',
                    'args = []\nhost = true\n', ''):
            with self.assertRaises(ConfigError):
                self.conf(CONF + base + bad)

    def test_meson_cross(self):
        import importlib.machinery
        v = importlib.machinery.SourceFileLoader('vendor', VENDOR)\
            .load_module()
        d = tempfile.mkdtemp()
        self.addCleanup(lambda: subprocess.run(['rm', '-rf', d]))
        env = {'NETBSD_TOOLDIR': '/t', 'NETBSD_SYSROOT': '/r',
               'NETBSD_TRIPLE': 'aarch64--netbsd', 'NETBSD_ARCH': 'aarch64'}
        old = {k: os.environ.get(k) for k in env}
        os.environ.update(env)
        try:
            v._meson_cross(d + '/x', 'clang')
        finally:
            for k, val in old.items():
                if val is None:
                    os.environ.pop(k)
                else:
                    os.environ[k] = val
        text = open(d + '/x').read()
        self.assertIn("c = ['/t/bin/aarch64--netbsd-clang', '--sysroot=/r']",
                      text)
        self.assertIn("cpu_family = 'aarch64'", text)
        self.assertIn("pkg_config_libdir = ['/r/usr/lib/pkgconfig', "
                      "'/r/usr/X11R7/lib/pkgconfig']", text)

    def test_requires_keys(self):
        with self.assertRaises(ConfigError):
            self.conf('name = "x"\n')


class TestLicense(unittest.TestCase):

    c = license.Classifier(DEFAULT_PERMISSIVE)

    def test_built_files(self):
        # Sources and headers a build read, below dist/ only, from the
        # dependency files, continuation lines included.
        with tempfile.TemporaryDirectory() as tmp:
            dist = os.path.join(tmp, 'dist')
            obj = os.path.join(tmp, 'obj', 'm')
            os.makedirs(os.path.join(dist, 'inc'))
            os.makedirs(obj)
            for f in ('a.c', 'inc/g.h', 'inc/m.h'):
                with open(os.path.join(dist, f), 'w') as fp:
                    fp.write('/* x */\n')
            with open(os.path.join(tmp, 'other.h'), 'w') as fp:
                fp.write('/* x */\n')
            with open(os.path.join(obj, 'a.d'), 'w') as fp:
                fp.write('a.o: %s/a.c \\\n  %s/inc/g.h %s/other.h\n'
                         'b.o: %s/inc/m.h %s/inc/g.h\n'
                         % (dist, dist, tmp, dist, dist))
            got = license.built_files([os.path.dirname(obj)], dist)
            self.assertEqual(got, [os.path.realpath(os.path.join(dist, f))
                                   for f in ('a.c', 'inc/g.h', 'inc/m.h')])

    def cls(self, text):
        return self.c.classify(license.license_of(text.encode()))

    def test_spdx(self):
        self.assertEqual(self.cls('// SPDX-License-Identifier: MIT\n'),
                         'permissive')
        self.assertEqual(self.cls('/* SPDX-License-Identifier: GPL-2.0 */\n'),
                         'gpl')
        self.assertEqual(
            self.cls('/* SPDX-License-Identifier: GPL-2.0 OR MIT */\n'),
            'permissive')
        self.assertEqual(
            self.cls('/* SPDX-License-Identifier: GPL-2.0 AND MIT */\n'),
            'gpl')
        self.assertEqual(
            self.cls('/* SPDX-License-Identifier: (GPL-2.0+ WITH '
                     'Linux-syscall-note) OR BSD-2-Clause */\n'),
            'permissive')
        self.assertEqual(
            self.cls('/* SPDX-License-Identifier: GPL-2.0 WITH '
                     'Linux-syscall-note */\n'), 'gpl-syscall-note')

    def test_first_tag_wins_and_comment_end(self):
        lic = license.license_of(
            b'<!-- SPDX-License-Identifier: MIT -->\n'
            b'/* SPDX-License-Identifier: GPL-2.0 */\n')
        self.assertEqual(lic, 'MIT')

    def test_boxed_comment(self):
        self.assertEqual(license.license_of(
            b'|* SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception'
            b'    *|\n'), 'Apache-2.0 WITH LLVM-exception')
        self.assertEqual(license.license_of(
            b'// SPDX-License-Identifier: MIT.\n'), 'MIT')

    def test_notices(self):
        self.assertEqual(self.cls('/*\n * Permission is hereby granted\n'),
                         'permissive')
        self.assertEqual(self.cls('/* GNU General Public License */\n'),
                         'gpl')
        self.assertEqual(self.cls('int x;\n'), 'unknown')

    def test_only_first_40_lines(self):
        text = 'x\n' * 40 + '// SPDX-License-Identifier: GPL-2.0\n'
        self.assertEqual(self.cls(text), 'unknown')

    def test_project_terms(self):
        c = license.Classifier([r'Apache-2\.0 WITH LLVM-exception'])
        self.assertEqual(c.classify('Apache-2.0 WITH LLVM-exception'),
                         'permissive')
        self.assertEqual(c.classify('MIT'), 'other')
        self.assertEqual(c.classify('GPL-2.0-only'), 'gpl')
        self.assertEqual(c.classify('LGPL-2.1-or-later'), 'gpl')


if __name__ == '__main__':
    unittest.main()


class KeptTextTest(unittest.TestCase):
    """Kept configured files lose this machine's paths."""

    def setUp(self):
        import importlib.machinery
        import importlib.util
        loader = importlib.machinery.SourceFileLoader('vendor_mod', VENDOR)
        spec = importlib.util.spec_from_loader('vendor_mod', loader)
        self.v = importlib.util.module_from_spec(spec)
        loader.exec_module(self.v)
        self.tmp = tempfile.TemporaryDirectory()
        t = self.tmp.name
        self.top = os.path.join(t, 'src')
        self.src = os.path.join(self.top, 'external', 'x')
        self.build = os.path.join(t, 'build')
        self.sysroot = os.path.join(t, 'destdir')
        write(os.path.join(self.top, 'build.sh'), b'')
        write(os.path.join(self.build, 'CMakeCache.txt'),
              b'CMAKE_INSTALL_PREFIX:PATH=/usr/lib/x-1\n')
        os.makedirs(self.src)

    def tearDown(self):
        self.tmp.cleanup()

    def test_paths_rewritten(self):
        os.environ['NETBSD_SYSROOT'] = self.sysroot
        try:
            data = ('"%s/dist" "%s" "-lz %s/usr/lib/libq.a"' % (
                self.src, self.build, self.sysroot)).encode()
            out = self.v._kept_text(data, self.build, self.src)
        finally:
            del os.environ['NETBSD_SYSROOT']
        self.assertEqual(out, b'"/usr/src/external/x/dist" "/usr/lib/x-1" '
                              b'"-lz /usr/lib/libq.a"')

    def test_home_path_refused(self):
        home = os.path.expanduser('~')
        if home == '/':
            self.skipTest('no home directory')
        data = ('"%s/elsewhere"' % home).encode()
        self.assertIsNone(self.v._kept_text(data, self.build, self.src))
