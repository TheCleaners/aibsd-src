"""Tests for the host probes of a CMake configuration
(nbimport/cmakechecks.py).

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

from nbimport import cmakechecks as cc                  # noqa: E402

TOP = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))

TMPL = '''#ifndef CONFIG_H
#define CONFIG_H
#cmakedefine HAVE_FOO ${HAVE_FOO}
#cmakedefine01 HAVE_BAR
#cmakedefine HAVE_BACKTRACE ${HAVE_BACKTRACE}
#define LLVM_DEFAULT_TARGET_TRIPLE "${LLVM_DEFAULT_TARGET_TRIPLE}"
#define PACKAGE_VERSION "${PACKAGE_VERSION}"
#endif
'''

CONFIGURED = '''#ifndef CONFIG_H
#define CONFIG_H
#define HAVE_FOO 1
#define HAVE_BAR 0
#define HAVE_BACKTRACE TRUE
#define LLVM_DEFAULT_TARGET_TRIPLE "x86_64--netbsd"
#define PACKAGE_VERSION "23.1.7"
#endif
'''

FOUND = 'int main(void) { return 0; }\n'
MISSING = '#include <no/such/header.h>\nint main(void) { return 0; }\n'


def checks():
    return {
        'HAVE_FOO': cc.Check('HAVE_FOO', True, 'C', FOUND, '.c'),
        'HAVE_BAR': cc.Check('HAVE_BAR', False, 'C', MISSING, '.c'),
        '_BT': cc.Check('_BT', True, 'C', FOUND, '.c', ['-DX=1'], ['-lm']),
        'HAVE_LIBQ': cc.Check('HAVE_LIBQ', False, 'C', FOUND, '.c', [],
                              ['-lq', '-lm']),
    }


class TemplateTest(unittest.TestCase):

    def test_include_probe_and_word_value(self):
        tmpl = ('#cmakedefine HAVE_MACH_H ${HAVE_MACH_H}\n'
                '#cmakedefine01 HAVE_UNI_H\n'
                '#define NATIVE ${NATIVE}\n')
        conf = '/* #undef HAVE_MACH_H */\n#define HAVE_UNI_H 1\n#define NATIVE X86\n'
        cs = {'HAVE_MACH_H': cc.include_check('HAVE_MACH_H', 'mach/mach.h'),
              'HAVE_UNI_H': cc.include_check('HAVE_UNI_H', 'unistd.h')}
        text, probes, used = cc.template(conf, tmpl, cs, {},
                                         {'NATIVE': '${N}'})
        self.assertEqual(text.split('\n'), [
            '@?HAVE_MACH_H@#define HAVE_MACH_H 1@/* #undef HAVE_MACH_H */',
            '@?HAVE_UNI_H@#define HAVE_UNI_H 1@#define HAVE_UNI_H 0',
            '#define NATIVE @{NATIVE}', ''])
        self.assertEqual((cs['HAVE_MACH_H'].ok, cs['HAVE_UNI_H'].ok),
                         (False, True))
        self.assertIn('#include <mach/mach.h>', cs['HAVE_MACH_H'].source)
        self.assertEqual(used, ['NATIVE'])

    def test_gated_probe_libs(self):
        cs = checks()
        cs['_DL'] = cc.Check('_DL', True, 'C', FOUND, '.c', [], ['-lq'])
        mk = cc.config_makefile('t', [], ['HAVE_LIBQ', '_DL'], cs, {},
                                {'q': 'HAVE_LIBQ'})
        self.assertIn("PROBE_LIBS._DL=\t$$(grep -qx 'HAVE_LIBQ=1' "
                      "probe.HAVE_LIBQ && echo -lq)", mk)
        self.assertIn('probe._DL: probe.HAVE_LIBQ', mk)
        self.assertIn('PROBE_LIBS.HAVE_LIBQ=\t-lq -lm', mk)

    def test_host_flags(self):
        from nbimport import bsdmk
        self.assertEqual(bsdmk.host_copts(
            ['-fPIC', '-Wall', '-Wno-class-memaccess', '-pedantic', '-O3',
             '-Werror=date-time', '-Wa,--noexecstack']),
            ['-fPIC', '-O3', '-Wa,--noexecstack'])
        self.assertEqual(bsdmk.host_ldflags(
            ['-Wl,--gc-sections', '-Wl,-rpath,$ORIGIN/../lib:', '-pthread']),
            ['-pthread'])

    def test_template(self):
        text, probes, used = cc.template(
            CONFIGURED, TMPL, checks(), {'HAVE_BACKTRACE': '_BT'},
            {'LLVM_DEFAULT_TARGET_TRIPLE': '${MACHINE_GNU_PLATFORM}'})
        lines = text.split('\n')
        self.assertEqual(lines[2], '@?HAVE_FOO@#define HAVE_FOO 1@'
                         '/* #undef HAVE_FOO */')
        self.assertEqual(lines[3], '@?HAVE_BAR@#define HAVE_BAR 1@'
                         '#define HAVE_BAR 0')
        # A followed check keeps CMake's rendering of the found form.
        self.assertEqual(lines[4], '@?_BT@#define HAVE_BACKTRACE TRUE@'
                         '/* #undef HAVE_BACKTRACE */')
        self.assertEqual(lines[5], '#define LLVM_DEFAULT_TARGET_TRIPLE '
                         '"@{LLVM_DEFAULT_TARGET_TRIPLE}"')
        self.assertEqual(lines[6], '#define PACKAGE_VERSION "23.1.7"')
        self.assertEqual(probes, ['HAVE_FOO', 'HAVE_BAR', '_BT'])
        self.assertEqual(used, ['LLVM_DEFAULT_TARGET_TRIPLE'])

    def test_unrelated_is_kept(self):
        self.assertEqual(cc.template('#define A 1\n', '#define A 1\n',
                                     checks()), (None, [], []))

    def test_refusals(self):
        with self.assertRaises(cc.CheckError):      # lengths differ
            cc.template(CONFIGURED, TMPL + 'x\n', checks())
        bad = CONFIGURED.replace('#define HAVE_FOO 1',
                                 '/* #undef HAVE_FOO */')
        with self.assertRaises(cc.CheckError):      # not as its check says
            cc.template(bad, TMPL, checks())
        gone = checks()
        gone['HAVE_FOO'] = cc.Check('HAVE_FOO', True, None, None, None)
        with self.assertRaises(cc.CheckError):      # program gone
            cc.template(CONFIGURED, TMPL, gone)

    def test_portable(self):
        c = cc.Check('V', True, 'C', '#include </src/top/llvm/cmake/u.h>\n'
                     'int main(void) { return 0; }\n', '.c', ['-DX'])
        p = cc.portable(c, '/src/top', '/b')
        self.assertEqual(p.source, '#include <llvm/cmake/u.h>\n'
                         'int main(void) { return 0; }\n')
        self.assertEqual(p.flags, ['-DX', '-I${IMPORT_SRCDIR}'])
        with self.assertRaises(cc.CheckError):
            cc.portable(cc.Check('V', True, 'C', 'char *p = "/b/x";\n', '.c'),
                        '/src/top', '/b')

    def test_lib(self):
        self.assertEqual(checks()['HAVE_LIBQ'].lib(), 'q')
        self.assertIsNone(checks()['_BT'].lib())

    def test_find_template(self):
        root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, root)
        for p in ('llvm/include/llvm/Config/config.h.cmake',
                  'clang/include/clang/Config/config.h.cmake'):
            os.makedirs(os.path.join(root, os.path.dirname(p)),
                        exist_ok=True)
            open(os.path.join(root, p), 'w').close()
        ins = [os.path.join(root, 'llvm/include/llvm/Config/config.h.cmake'),
               os.path.join(root, 'clang/include/clang/Config/config.h.cmake')]
        self.assertEqual(cc.find_template('include/llvm/Config/config.h',
                                          ins, root),
                         'llvm/include/llvm/Config/config.h.cmake')
        self.assertEqual(cc.find_template(
            'tools/clang/include/clang/Config/config.h', ins, root),
            'clang/include/clang/Config/config.h.cmake')


def bmake():
    for m in (os.environ.get('BMAKE'), 'bmake', 'nbmake',
              os.path.join(os.environ.get('TOOLDIR', '/nonexistent'),
                           'bin', 'nbmake')):
        if m and shutil.which(m):
            return m
    return None


class ConfigMakefileTest(unittest.TestCase):
    """The configuration directory's Makefile, run by a BSD make with
    the host's compiler: probes, probes.mk and a header."""

    def test_run(self):
        if not bmake():
            raise RuntimeError('needs a BSD make: put one on the path, or '
                               'set BMAKE or TOOLDIR')
        cs = checks()
        text, probes, _ = cc.template(
            CONFIGURED, TMPL, cs, {'HAVE_BACKTRACE': '_BT'},
            {'LLVM_DEFAULT_TARGET_TRIPLE': 'x'})
        probes.append('HAVE_LIBQ')
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d)
        kept = os.path.join(d, 'kept')
        os.makedirs(os.path.join(kept, 'probes'))
        os.makedirs(os.path.join(kept, 'inc'))
        with open(os.path.join(kept, 'inc', 'config.h.in'), 'w') as f:
            f.write(text)
        for v in probes:
            with open(os.path.join(kept, 'probes', v + '.c'), 'w') as f:
                f.write(cs[v].source)
        mk = cc.config_makefile('test', ['inc/config.h'], probes, cs,
                                {'LLVM_DEFAULT_TARGET_TRIPLE':
                                 '${TRIPLE}'})
        with open(os.path.join(d, 'Makefile'), 'w') as f:
            f.write(mk)
        cc_ = shutil.which('cc') or shutil.which('gcc')
        r = subprocess.run(
            [bmake(), '-m', os.path.join(TOP, 'share/mk'),
             'MAKECONF=/dev/null', 'NETBSDSRCDIR=' + TOP, 'MKOBJ=no',
             'HOST_CC=' + cc_, 'HOST_CXX=' + cc_, 'TOOL_AWK=awk',
             'TOOL_SED=sed', 'IMPORT_KEPTDIR=' + kept,
             'TRIPLE=x86_64--netbsd', 'realall'],
            cwd=d, capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
        with open(os.path.join(d, 'probes.mk')) as f:
            res = dict(line.strip().split('=') for line in f)
        self.assertEqual(res, {'HAVE_FOO': '1', 'HAVE_BAR': '0',
                               '_BT': '1', 'HAVE_LIBQ': '0'})
        with open(os.path.join(d, 'inc', 'config.h')) as f:
            h = f.read()
        self.assertIn('#define HAVE_FOO 1\n', h)
        self.assertIn('#define HAVE_BAR 0\n', h)
        self.assertIn('#define HAVE_BACKTRACE TRUE\n', h)
        self.assertIn('#define LLVM_DEFAULT_TARGET_TRIPLE '
                      '"x86_64--netbsd"\n', h)


if __name__ == '__main__':
    unittest.main()
