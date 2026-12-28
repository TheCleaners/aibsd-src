#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
"""Tests for Rust targets in the meson reader, on a small meson project
with a crate from a .wrap file, a procedural macro and generated
source; for what a switch's targets need; and for vendor crates.

    python3 -m unittest discover -s tools/import/tests
"""

import hashlib
import io
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from nbimport import bsdmk, crates, meson             # noqa: E402
from nbimport.desc import Crate, Target                # noqa: E402

FILES = {
    'proj/meson.build': '''
project('proj', 'c', 'rust', default_options : ['rust_std=2021',
  'sysconfdir=/etc'])
dep = subproject('dep').get_variable('dep')
mac = import('rust').proc_macro('mac', 'mac.rs',
  rust_args : ['-Aunused_imports'])
list = custom_target('list', output : 'list.rs', input : 'gen.txt',
  command : ['cp', '@INPUT@', '@OUTPUT@'])
st = static_library('st', structured_sources(['st/lib.rs', list]),
  rust_abi : 'rust')
gen = custom_target('gen', output : 'gen.rs', input : 'gen.txt',
  command : ['cp', '@INPUT@', '@OUTPUT@'])
genlib = static_library('genlib', gen, rust_abi : 'rust')
core = static_library('core', 'core/lib.rs', rust_abi : 'c',
  link_with : [dep, mac, genlib, st], rust_args : ['--cfg', 'feature="x"'])
other = static_library('other', 'o.c')
patched = static_library('patched', 'pat/lib.rs', rust_abi : 'rust')
patc = static_library('patc', 'patc/one.c', 'patc/two.c')
shared_library('drv', 'drv.c', link_with : [core, other],
  c_args : '-DHAVE_X', link_args : '-lm')
shared_library('plain', 'drv2.c', link_with : other, link_args : '-lm')
install_data('gen.txt', install_dir : get_option('sysconfdir') / 'proj')
''',
    'proj/subprojects/dep.wrap': '[wrap-file]\ndirectory = dep-1.0\n'
                                 'patch_directory = dep\n',
    'proj/subprojects/packagefiles/dep/meson.build': '''
project('dep', 'rust')
dep = static_library('dep', 'src/lib.rs', rust_abi : 'rust')
''',
    'crates/dep-1.0/src/lib.rs': 'pub fn two() -> i32 { 2 }\n',
    'proj/mac.rs': '''
use proc_macro::TokenStream;
#[proc_macro]
pub fn three(_: TokenStream) -> TokenStream { "3".parse().unwrap() }
''',
    'proj/gen.txt': 'pub fn four() -> i32 { 4 }\n',
    'proj/core/lib.rs': '''
mod part;
#[no_mangle]
pub extern "C" fn core_sum() -> i32 {
    dep::two() + mac::three!() + genlib::four() + st::list::four() + part::one()
}
''',
    'proj/st/lib.rs': 'pub mod list;\n',
    'proj/core/part.rs': 'pub fn one() -> i32 { 1 }\n',
    'proj/pat/lib.rs': 'pub mod sub;\n',
    'proj/pat/sub/mod.rs': 'pub mod one;\npub mod two;\n',
    'proj/pat/sub/one.rs': 'pub fn one() -> i32 {\n    1\n}\n',
    'proj/pat/sub/two.rs': 'pub fn two() -> i32 {\n    2\n}\n',
    'proj/patc/one.h': 'int one(void);\n',
    'proj/patc/one.c': '#include "one.h"\n'
                       'int one(void) {\n    return 1;\n}\n',
    'proj/patc/two.c': 'int two(void) { return 2; }\n',
    'one.patch': '''What it is for.

--- a/pat/sub/one.rs
+++ b/pat/sub/one.rs
@@ -1,3 +1,3 @@
 pub fn one() -> i32 {
-    1
+    11
 }
--- a/patc/one.c
+++ b/patc/one.c
@@ -1,4 +1,4 @@
 #include "one.h"
 int one(void) {
-    return 1;
+    return 11;
 }
''',
    'proj/o.c': 'int o(void) { return 1; }\n',
    'proj/drv.c': 'int core_sum(void);\nint o(void);\n'
                  'int drv(void) { return core_sum() + o(); }\n',
    'proj/drv2.c': 'int o(void);\nint p(void) { return o(); }\n',
}


def tools():
    return all(shutil.which(t) for t in ('meson', 'ninja', 'cc', 'rustc'))


@unittest.skipUnless(tools(), 'needs meson, ninja, cc and rustc')
class RustTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.tmp = os.path.realpath(tempfile.mkdtemp())
        for f, text in FILES.items():
            p = os.path.join(cls.tmp, f)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, 'w') as g:
                g.write(text)
        cls.src = os.path.join(cls.tmp, 'proj')
        cls.crates = os.path.join(cls.tmp, 'crates')
        cls.build = os.path.join(cls.tmp, 'build')
        # As vendor lays the project out for meson.
        import importlib.machinery
        import importlib.util
        loader = importlib.machinery.SourceFileLoader(
            'vendor_script', os.path.join(os.path.dirname(HERE), 'vendor'))
        spec = importlib.util.spec_from_loader('vendor_script', loader)
        vendor = importlib.util.module_from_spec(spec)
        loader.exec_module(vendor)
        cls.vendor = vendor
        patched = os.path.join(cls.build, meson.PATCHED)
        vendor._meson_layout(
            cls.src, cls.crates, cls.build + '.src', patched,
            vendor._patched(cls.src, [os.path.join(cls.tmp, 'one.patch')],
                            patched))
        for c in (['meson', 'setup', cls.build, cls.build + '.src'],
                  ['ninja', '-C', cls.build]):
            r = subprocess.run(c, capture_output=True, text=True)
            if r.returncode:
                raise RuntimeError(r.stdout + r.stderr)
        cls.targets = meson.read(cls.build, cls.src, crates=cls.crates)
        cls.rust = {c.id: c for c in cls.targets['rust'].crates}

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp)

    def tearDown(self):
        bsdmk.SWITCHES = ({})

    def test_crates(self):
        self.assertEqual({k: (c.type, c.host) for k, c in self.rust.items()},
                         {'dep': ('rlib', False),
                          'mac': ('proc-macro', True),
                          'genlib': ('rlib', False),
                          'st': ('rlib', False),
                          'patched': ('rlib', False),
                          'core': ('staticlib', False)})
        self.assertEqual(sorted(self.rust['core'].deps),
                         ['dep', 'genlib', 'mac', 'st'])
        self.assertEqual(self.rust['core'].edition, '2021')
        self.assertIn('feature="x"', self.rust['core'].flags)

    def test_order(self):
        """Each crate after those it uses."""
        seen = set()
        for c in self.targets['rust'].crates:
            self.assertLessEqual(set(c.deps), seen)
            seen.add(c.id)

    def test_places(self):
        self.assertEqual(self.rust['core'].root, 'core/lib.rs')
        self.assertEqual(self.rust['dep'].root, '@C/dep-1.0/src/lib.rs')
        self.assertEqual(self.rust['genlib'].root, '@K/gen.rs')
        self.assertEqual(self.targets['rust'].kept,
                         ['gen.rs', 'list.rs', 'patched/pat/sub/one.rs'])

    def test_structured(self):
        st = self.rust['st']
        self.assertEqual(st.root, '@F/lib.rs')
        self.assertEqual(st.files, {'lib.rs': 'st/lib.rs',
                                    'list.rs': '@K/list.rs'})
        mk = bsdmk.makefile(self.targets['rust'], 'test', None)
        self.assertIn('RUST_SRC.st=\tlib.rs\n', mk)
        self.assertIn('RUST_FILES.st=\tlib.rs=${IMPORT_SRCDIR}/st/lib.rs '
                      'list.rs=${IMPORT_KEPTDIR}/list.rs\n', mk)

    def test_patched(self):
        """A crate with a patched file is put together from dist/ and
        the kept file; dist/ is as it was."""
        c = self.rust['patched']
        self.assertEqual(c.root, '@F/lib.rs')
        self.assertEqual(c.files, {
            'lib.rs': 'pat/lib.rs', 'sub/mod.rs': 'pat/sub/mod.rs',
            'sub/one.rs': '@K/patched/pat/sub/one.rs',
            'sub/two.rs': 'pat/sub/two.rs'})
        with open(os.path.join(self.build, 'patched/pat/sub/one.rs')) as f:
            self.assertIn('11', f.read())
        with open(os.path.join(self.src, 'pat/sub/one.rs')) as f:
            self.assertEqual(f.read(), FILES['proj/pat/sub/one.rs'])

    def test_patched_c(self):
        """A patched C source is built from the kept file, and finds
        the headers beside it in dist/."""
        t = self.targets['libpatc']
        self.assertEqual([s.path for s in t.sources],
                         ['@K/patched/patc/one.c', 'patc/two.c'])
        self.assertEqual(t.kept, ['patched/patc/one.c'])
        mk = bsdmk.makefile(t, 'test', self.src)
        self.assertLess(
            mk.index('.PATH.c:\t${IMPORT_KEPTDIR}/patched/patc\n'),
            mk.index('.PATH.c:\t${IMPORT_SRCDIR}/patc\n'))
        self.assertIn('CPPFLAGS.one.c+=\t-iquote ${IMPORT_SRCDIR}/patc\n',
                      mk)

    def test_patched_header(self):
        """A patched header the C sources include is an error."""
        p = os.path.join(self.build, meson.PATCHED, 'patc/one.h')
        shutil.copy(os.path.join(self.src, 'patc/one.h'), p)
        try:
            with self.assertRaisesRegex(meson.MesonError, 'patc/one.h'):
                meson.read(self.build, self.src, crates=self.crates)
        finally:
            os.remove(p)

    def test_stale_patch(self):
        """A patch that no longer applies is an error."""
        p = os.path.join(self.tmp, 'stale.patch')
        with open(p, 'w') as f:
            f.write(FILES['one.patch'].replace('-    1\n', '-    3\n'))
        with self.assertRaises(subprocess.CalledProcessError):
            self.vendor._patched(self.src, [p],
                                 os.path.join(self.tmp, 'stale'))

    def test_only_without(self):
        ts = meson.read(self.build, self.src, crates=self.crates,
                        only={'m': ['drv']}, without=['-DHAVE_X'])
        self.assertIn('m', self.targets['libplain'].syslibs)
        self.assertNotIn('m', ts['libplain'].syslibs)
        self.assertIn('m', ts['libdrv'].syslibs)
        self.assertIn('-DHAVE_X', self.targets['libdrv'].langflags['C'])
        self.assertNotIn('-DHAVE_X', ts['libdrv'].langflags['C'])

    def test_etc(self):
        """A file for /etc goes there, not below the prefix."""
        mk = bsdmk.makefile(self.targets['install-files'], 'test', None)
        self.assertIn('${DESTDIR}/etc/proj/', mk)
        self.assertNotIn('${IMPORT_FILES_PREFIX}//etc', mk)

    def test_library(self):
        drv = self.targets['libdrv']
        self.assertEqual(drv.rustlibs, ['core'])
        self.assertEqual(sorted(drv.libs), ['core', 'other'])
        mk = bsdmk.makefile(drv, 'test', None)
        self.assertIn('${.OBJDIR}/../rust', mk)
        self.assertNotIn('../libcore', mk)

    def test_makefile(self):
        mk = bsdmk.makefile(self.targets['rust'], 'test', None)
        self.assertIn('RUST_SRC.dep=\t${IMPORT_CRATESDIR}/dep-1.0/src/lib.rs',
                      mk)
        self.assertIn('RUST_SRC.genlib=\t${IMPORT_KEPTDIR}/gen.rs', mk)
        self.assertIn('RUST_TYPE.mac=\tproc-macro', mk)
        self.assertNotIn(self.tmp, mk)
        self.assertTrue(mk.endswith('.include <bsd.rust.mk>\n'))

    def test_switched_target(self):
        """What only the switched target needs is conditional; the rest
        is as without it."""
        ts = {k: t for k, t in self.targets.items() if t.kind != 'files'}
        bsdmk.SWITCHES = ({'MKRUST': {'flags': {}, 'sources': [],
                                       'targets': ['drv'], 'files': []}})
        line = bsdmk.subdirs(ts)
        self.assertEqual(line, 'SUBDIR=\t'
                         'libother libpatc ${${MKRUST:Uyes} != "no":?rust:} .WAIT '
                         'libplain ${${MKRUST:Uyes} != "no":?libdrv:}')


class SwitchTargetTest(unittest.TestCase):

    def tearDown(self):
        bsdmk.SWITCHES = ({})

    def test_unknown_target(self):
        bsdmk.SWITCHES = ({'MKRUST': {'flags': {}, 'sources': [],
                                       'targets': ['x'], 'files': []}})
        with self.assertRaises(bsdmk.EmitError):
            bsdmk.subdirs({})

    def test_quoted_flag(self):
        t = Target('rust', 'rust')
        t.crates = [Crate('a', 'a', 'rlib', True, 'a.rs', '2021',
                          flags=['--cfg', 'feature="x"'])]
        mk = bsdmk.makefile(t, 'test', None)
        self.assertIn('RUST_HOST.a=\tyes', mk)
        self.assertIn("RUST_FLAGS.a=\t--cfg 'feature=\"x\"'", mk)


class CratesTest(unittest.TestCase):

    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.dir = os.path.join(self.tmp, 'crates')
        self.src = os.path.join(self.tmp, 'archives')
        os.mkdir(self.dir)
        os.mkdir(self.src)

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def archive(self, names, sha=None):
        b = io.BytesIO()
        with tarfile.open(fileobj=b, mode='w:gz') as t:
            for n in names:
                i = tarfile.TarInfo(n)
                i.size = 2
                t.addfile(i, io.BytesIO(b'x\n'))
        with open(os.path.join(self.src, 'x-1.0.0.crate'), 'wb') as f:
            f.write(b.getvalue())
        with open(os.path.join(self.dir, 'crates.conf'), 'w') as f:
            f.write('[x]\nversion = "1.0.0"\nlicense = "MIT"\nsha256 = "%s"\n'
                    % (sha or hashlib.sha256(b.getvalue()).hexdigest()))

    def test_unpack_and_verify(self):
        self.archive(['x-1.0.0/src/lib.rs', 'x-1.0.0/.hidden'])
        self.assertEqual(crates.update(self.dir, self.src), ['x-1.0.0'])
        self.assertEqual(crates.verify(self.dir, self.src), [])
        self.assertEqual(crates.update(self.dir, self.src), [])
        with open(os.path.join(self.dir, 'x-1.0.0/src/lib.rs'), 'a') as f:
            f.write('y')
        os.mkdir(os.path.join(self.dir, 'y-1'))
        self.assertEqual(crates.verify(self.dir, self.src),
                         ['changed\tx-1.0.0/src/lib.rs', 'extra\ty-1'])

    def test_refused(self):
        self.archive(['x-1.0.0/a'], sha='0' * 64)
        with self.assertRaises(ValueError):
            crates.update(self.dir, self.src)
        for bad in ('x-1.0.0/../../a', 'y/a'):
            self.archive([bad])
            with self.assertRaises(ValueError, msg=bad):
                crates.update(self.dir, self.src)


if __name__ == '__main__':
    unittest.main()
