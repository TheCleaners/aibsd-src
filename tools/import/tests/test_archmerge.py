"""Tests for merging the ports' outputs (nbimport/archmerge.py) and the
emitter's per-port kept files (bsdmk.PER_ARCH).

    python3 -m unittest discover -s tools/import/tests
"""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from nbimport import archmerge as am                    # noqa: E402
from nbimport import bsdmk                              # noqa: E402

X86_64 = '''.include <bsd.init.mk>
LIB=	LLVMSupport
SRCS+=	blake3.c
SRCS+=	blake3_sse2_x86-64_unix.S
SRCS+=	blake3_avx2_x86-64_unix.S
LDFLAGS+=	-Wl,-rpath,$$ORIGIN/../lib/x86_64--netbsd
.include <bsd.lib.mk>'''.split('\n')

I386 = '''.include <bsd.init.mk>
LIB=	LLVMSupport
SRCS+=	blake3.c
LDFLAGS+=	-Wl,-rpath,$$ORIGIN/../lib/i486--netbsdelf
.include <bsd.lib.mk>'''.split('\n')

AARCH64 = '''.include <bsd.init.mk>
LIB=	LLVMSupport
SRCS+=	blake3.c
LDFLAGS+=	-Wl,-rpath,$$ORIGIN/../lib/aarch64--netbsd
.include <bsd.lib.mk>'''.split('\n')


def _bmake():
    for m in ('bmake', 'nbmake'):
        p = shutil.which(m)
        if p:
            return p
    return None


class TestMerge(unittest.TestCase):

    def test_common_lines_once(self):
        m = am.merge([('x86_64', X86_64), ('i386', I386)])
        self.assertEqual(m.count('LIB=\tLLVMSupport'), 1)
        self.assertEqual(m.count('SRCS+=\tblake3.c'), 1)
        self.assertIn('.if ${IMPORT_ARCH} == "x86_64"', m)
        self.assertIn('.elif ${IMPORT_ARCH} == "i386"', m)

    def test_projection_gives_each_port_back(self):
        vs = [('x86_64', X86_64), ('i386', I386), ('aarch64', AARCH64)]
        m = am.merge(vs)
        for a, ls in vs:
            self.assertEqual(am.project(m, a), ls)

    def test_port_missing_lines_has_no_branch(self):
        m = am.merge([('x86_64', X86_64), ('i386', I386)])
        # x86_64's assembly and run path, then i386's run path alone.
        i = m.index('SRCS+=\tblake3_sse2_x86-64_unix.S')
        self.assertEqual(m[i - 1], '.if ${IMPORT_ARCH} == "x86_64"')
        self.assertEqual(m[i + 3:i + 6], [
            '.elif ${IMPORT_ARCH} == "i386"',
            'LDFLAGS+=\t-Wl,-rpath,$$ORIGIN/../lib/i486--netbsdelf',
            am.ENDIF])

    def test_same_text_one_branch(self):
        other = [x.replace('aarch64--netbsd', 'i486--netbsdelf')
                 for x in AARCH64]
        m = am.merge([('x86_64', X86_64), ('i386', I386),
                      ('aarch64', other)])
        self.assertIn('.elif ${IMPORT_ARCH} == "i386" || '
                      '${IMPORT_ARCH} == "aarch64"', m)

    def test_identical_has_no_condition(self):
        m = am.merge([('x86_64', X86_64), ('i386', list(X86_64))])
        self.assertEqual(m, X86_64)

    def test_rerun_replaces_own_lines(self):
        m = am.merge([('x86_64', X86_64), ('i386', I386)])
        new = [x.replace('blake3_avx2', 'blake3_avx512') for x in X86_64]
        again = am.merge([('x86_64', new), ('i386', am.project(m, 'i386'))])
        self.assertEqual(am.project(again, 'x86_64'), new)
        self.assertEqual(am.project(again, 'i386'), I386)

    def test_unbalanced_difference_refused(self):
        a = ['A=1', '.if defined(X)', 'B=1', '.endif', 'C=1']
        b = ['A=1', '.ifdef Y', 'B=1', '.endif', 'C=1']
        with self.assertRaises(am.MergeError):
            am.merge([('x86_64', a), ('i386', b)])

    def test_else_of_outer_conditional_refused(self):
        a = ['.if defined(X)', 'A=1', '.else', 'A=2', '.endif']
        b = ['.if defined(X)', 'A=1', '.elif defined(Y)', 'A=3', '.endif']
        with self.assertRaises(am.MergeError):
            am.merge([('x86_64', a), ('i386', b)])

    def test_own_markers_refused(self):
        with self.assertRaises(am.MergeError):
            am.merge([('x86_64', ['.if ${IMPORT_ARCH} == "x86_64"']),
                      ('i386', [])])

    def test_old_condition_form_read(self):
        old = [x.replace('IMPORT_ARCH', 'MACHINE_ARCH') for x in
               am.merge([('x86_64', X86_64), ('i386', I386)])]
        self.assertEqual(am.project(old, 'i386'), I386)

    def test_projection_checks_shape(self):
        with self.assertRaises(am.MergeError):
            am.project(['.if ${IMPORT_ARCH} == "x86_64"', 'A=1'],
                       'x86_64')
        with self.assertRaises(am.MergeError):
            am.project([am.ENDIF], 'x86_64')

    @unittest.skipUnless(_bmake(), 'no BSD make')
    def test_make_reads_each_port(self):
        """What make sees for each port is that port's Makefile."""
        make = _bmake() or 'bmake'
        m = am.merge([('x86_64', X86_64), ('i386', I386)])
        lines = ['IMPORT_ARCH=\t${MACHINE_ARCH}']
        lines += [x for x in m if not x.startswith('.include')]
        lines += ['all:', '\t@echo ${SRCS} ${LDFLAGS}']
        with tempfile.TemporaryDirectory() as d:
            mk = os.path.join(d, 'Makefile')
            with open(mk, 'w') as f:
                f.write('\n'.join(lines) + '\n')
            for arch, want in (('x86_64', 'blake3_avx2_x86-64_unix.S'),
                               ('i386', 'i486--netbsdelf')):
                r = subprocess.run([make, '-f', mk,
                                    'MACHINE_ARCH=' + arch],
                                   capture_output=True, text=True,
                                   cwd=d, check=True)
                self.assertIn(want, r.stdout)
            r = subprocess.run([make, '-f', mk, 'MACHINE_ARCH=i386'],
                               capture_output=True, text=True, cwd=d,
                               check=True)
            self.assertNotIn('x86-64', r.stdout)


class TestTree(unittest.TestCase):

    def setUp(self):
        self.d = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.d)

    def tree(self, name, files):
        top = os.path.join(self.d, name)
        for p, text in files.items():
            os.makedirs(os.path.join(top, os.path.dirname(p)),
                        exist_ok=True)
            with open(os.path.join(top, p), 'w') as f:
                f.write(text)
        return top

    def read(self, top, p):
        with open(os.path.join(top, p)) as f:
            return f.read()

    def test_two_ports_then_rerun(self):
        x = self.tree('x', {
            'lib/Makefile': '\n'.join(X86_64),
            'kept/include/a.h': 'common\n',
            'kept-x86_64/include/config.h': 'x86_64--netbsd\n'})
        i = self.tree('i', {
            'lib/Makefile': '\n'.join(I386),
            'kept/include/a.h': 'common\n',
            'kept-i386/include/config.h': 'i486--netbsdelf\n'})
        out = os.path.join(self.d, 'out')
        am.merge_tree(os.path.join(self.d, "none"), x,
                      'x86_64', out)
        self.assertEqual(am.read_arches(out), ['x86_64'])
        out2 = os.path.join(self.d, 'out2')
        am.merge_tree(out, i, 'i386', out2)
        self.assertEqual(am.read_arches(out2), ['x86_64', 'i386'])
        self.assertEqual(self.read(out2, 'kept-x86_64/include/config.h'),
                         'x86_64--netbsd\n')
        self.assertEqual(self.read(out2, 'kept-i386/include/config.h'),
                         'i486--netbsdelf\n')
        merged = self.read(out2, 'lib/Makefile').split('\n')
        self.assertEqual(am.project(merged, 'i386'), I386)
        # x86_64 again: i386's lines and kept files stay.
        out3 = os.path.join(self.d, 'out3')
        am.merge_tree(out2, x, 'x86_64', out3)
        self.assertEqual(am.read_arches(out3), ['x86_64', 'i386'])
        self.assertEqual(self.read(out3, 'kept-i386/include/config.h'),
                         'i486--netbsdelf\n')
        self.assertEqual(self.read(out3, 'lib/Makefile'),
                         self.read(out2, 'lib/Makefile'))

    def test_unlisted_kept_difference_refused(self):
        x = self.tree('x', {'lib/Makefile': 'A=1', 'kept/c.h': 'x\n'})
        i = self.tree('i', {'lib/Makefile': 'A=1', 'kept/c.h': 'i\n'})
        out = os.path.join(self.d, 'out')
        am.merge_tree(os.path.join(self.d, 'none'), x, 'x86_64', out)
        with self.assertRaisesRegex(am.MergeError, 'kept/c.h'):
            am.merge_tree(out, i, 'i386', os.path.join(self.d, 'out2'))

    def test_different_files_refused(self):
        x = self.tree('x', {'a/Makefile': 'A=1'})
        i = self.tree('i', {'b/Makefile': 'A=1'})
        out = os.path.join(self.d, 'out')
        am.merge_tree(os.path.join(self.d, 'none'), x, 'x86_64', out)
        with self.assertRaisesRegex(am.MergeError, 'b/Makefile'):
            am.merge_tree(out, i, 'i386', os.path.join(self.d, 'out2'))


class TestPerArchEmit(unittest.TestCase):

    def tearDown(self):
        bsdmk.PER_ARCH = frozenset()

    def test_include_dir_gets_ports_dir(self):
        bsdmk.PER_ARCH = frozenset({'include/llvm/Config/llvm-config.h'})
        self.assertEqual(bsdmk._path('-I@K/include'),
                         '-I${IMPORT_KEPTDIR}/include '
                         '-I${IMPORT_KEPTDIR.md}/include')
        self.assertEqual(bsdmk._path('-I@K/tools/clang/include'),
                         '-I${IMPORT_KEPTDIR}/tools/clang/include')

    def test_file_goes_to_ports_dir(self):
        bsdmk.PER_ARCH = frozenset({'cmake/LLVMConfig.cmake'})
        self.assertEqual(bsdmk._kept_top('cmake/LLVMConfig.cmake'),
                         '${IMPORT_KEPTDIR.md}')
        self.assertEqual(bsdmk._kept_top('cmake/Other.cmake'),
                         '${IMPORT_KEPTDIR}')

    def test_none_unchanged(self):
        self.assertEqual(bsdmk._path('-I@K/include'),
                         '-I${IMPORT_KEPTDIR}/include')


if __name__ == '__main__':
    unittest.main()
