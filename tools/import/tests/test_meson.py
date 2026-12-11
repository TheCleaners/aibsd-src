"""Tests for the meson reader, on a small meson project configured and
built in a temporary directory.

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

from nbimport import bsdmk, meson                     # noqa: E402

FILES = {
    'proj/meson.build': '''
project('proj', 'c', version : '1.2.3')
conf = configuration_data()
conf.set('CONF', 1)
config_file = configure_file(configuration : conf, output : 'config.h')
configure_file(configuration : conf, output : 'proj.h',
  install_dir : get_option('includedir'))
install_headers('a/pub.h', subdir : 'proj')
install_data('table.def', install_dir : get_option('datadir') / 'proj',
  install_tag : 'runtime')
add_project_arguments('-include', meson.current_build_dir() / 'config.h',
                      language : 'c')
python3 = import('python').find_installation()
table = custom_target('table', output : 'table.h', input : 'table.def',
  command : [python3, files('gen.py'), '@INPUT@', '@OUTPUT@'])
liba = both_libraries('a', 'a/one.c', 'a/two.c', table,
  version : '3.1.0', c_args : ['-DPATH="/usr/share/x"'])
subdir('sub')
executable('prog', 'main.c', link_with : liba.get_shared_lib())
custom_target('manifest', output : 'proj.json', input : 'table.def',
  command : [python3, files('gen.py'), '@INPUT@', '@OUTPUT@'],
  install : true, install_dir : get_option('datadir') / 'proj',
  install_tag : 'runtime')
gen_c = custom_target('gen_c', output : 'gen.c',
  command : [python3, files('gensrc.py')], capture : true)
gen_h = custom_target('gen_h', output : 'gen.h', input : 'table.def',
  command : [python3, files('gen.py'), '@INPUT@', '@OUTPUT@'])
libc = static_library('c', 'c/c.c', gen_c, gen_h)
# Only archives, linked whole; no version (its release in its name).
shared_library('w-1.2', link_whole : libc)
# A library and a program of one name.
static_library('dup', 'o/y.c')
# Loaded by name, not linked.
shared_library('mod', 'o/y.c', name_prefix : '')
executable('dup', 'main.c', link_with : liba.get_shared_lib())
''',
    'proj/sub/meson.build': '''
libb = shared_library('b', 'b.c', '../o/y.c', link_with : liba.get_shared_lib(),
  version : '2.0.0')
''',
    'proj/gen.py': 'import sys\n'
                   'w = open(sys.argv[1]).read().split()[0]\n'
                   'open(sys.argv[2], "w").write("#define TABLE \\"%s\\"\\n" % w)\n',
    'proj/table.def': 'seven\n',
    'proj/gensrc.py': 'print("int gen(void) { return 4; }")\n',
    'proj/c/c.c': '#include "gen.h"\n'
                  'int gen(void);\n'
                  'const char *c(void) { return gen() ? TABLE : ""; }\n',
    'proj/a/one.c': 'int one(void) { return CONF; }\n',
    'proj/a/two.c': '#include "table.h"\n'
                    'const char *two(void) { return TABLE PATH; }\n',
    'proj/sub/b.c': 'int one(void);\nint b(void) { return one(); }\n',
    'proj/o/y.c': 'int y(void) { return 5; }\n',
    'proj/a/pub.h': 'int one(void);\n',
    'proj/main.c': 'int one(void);\nint main(void) { return one() - 1; }\n',
}


def tools():
    return all(shutil.which(t) for t in ('meson', 'ninja', 'cc'))


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as f:
        f.write(data)


@unittest.skipUnless(tools(), 'needs meson, ninja, cc')
class MesonTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.src = os.path.join(cls.tmp, 'up')
        cls.build = os.path.join(cls.tmp, 'build')
        for name, data in FILES.items():
            write(os.path.join(cls.src, name), data)
        run = dict(stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                   check=True)
        subprocess.run(['meson', 'setup', '-Dbuildtype=release',
                        cls.build, os.path.join(cls.src, 'proj')], **run)
        subprocess.run(['ninja', '-C', cls.build], **run)
        cls.ts = meson.read(cls.build, cls.src, warn=lambda m: None)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp)

    def test_targets(self):
        self.assertEqual(sorted(self.ts), ['dup', 'install-devel', 'install-runtime',
                                       'liba', 'libb', 'libc', 'libdup',
                                       'libw-1.2', 'mod', 'prog'])

    def test_generated_sources(self):
        # Made at import time, kept, compiled from the kept directory;
        # a generated header is kept, not compiled.
        c = self.ts['libc']
        self.assertEqual(sorted(s.path for s in c.sources),
                         ['@K/gen.c', 'proj/c/c.c'])
        self.assertEqual(c.kept, ['config.h', 'gen.c', 'gen.h'])
        self.assertEqual(c.importgen['gen.c'],
                         'python3 @S/proj/gensrc.py > @B/gen.c')
        mk = bsdmk.makefile(c, 'test', self.src)
        self.assertIn('.PATH.c:\t${IMPORT_KEPTDIR}\n', mk)
        self.assertIn('SRCS+=\t\tgen.c\n', mk)

    def test_sysroot(self):
        # The sysroot's /usr/include is the compiler's default; another
        # directory in it is the destdir's (@D/, ${DESTDIR}/ in make).
        root = os.path.join(self.tmp, 'root')
        fl = meson._flags(['-I' + root + '/usr/include',
                           '-isystem', root + '/usr/X11R7/include', '-O2'],
                          self.build, self.src, None, set(), set(), 't',
                          None, False, sysroot=root)
        self.assertEqual(fl, ['-isystem@D/usr/X11R7/include', '-O2'])
        self.assertEqual(bsdmk._word(fl[0]),
                         '-isystem${DESTDIR}/usr/X11R7/include')
        with self.assertRaises(meson.MesonError):
            meson._flags(['-I' + root + '/usr/include'], self.build,
                         self.src, None, set(), set(), 't', None, False)

    def test_sysroot_link(self):
        # Shared libraries from the sysroot are system libraries; one
        # outside /usr/lib (LLVM's) brings its directory and run-time
        # path; -L and -rpath-link to /usr/lib are dropped.
        root = os.path.join(self.tmp, 'root')
        t = meson.Target('prog', 'p')
        meson._link(t, {'name': 'p'}, [
            root + '/usr/lib/libz.so', '-lm', '-L' + root + '/usr/lib',
            '-Wl,-rpath-link,' + root + '/usr/X11R7/lib',
            root + '/usr/lib/llvm-23/lib/libLLVM.so'],
            self.build, self.src, {}, sysroot=root)
        self.assertEqual(t.syslibs, ['z', 'm', 'LLVM'])
        # Library directories take a compat build's subdirectory (@M).
        self.assertEqual(t.ldflags, ['-Wl,-rpath-link,@D/usr/X11R7/lib@MLIB@',
                                     '-L@D/usr/lib/llvm-23/lib@MLIB@',
                                     '-Wl,-rpath,/usr/lib/llvm-23/lib@MLIB@'])
        mk = bsdmk.makefile(t, 'test', self.src)
        self.assertIn('-L${DESTDIR}/usr/lib/llvm-23/lib${MLIBDIR:D/${MLIBDIR}}'
                      ' -Wl,-rpath,/usr/lib/llvm-23/lib${MLIBDIR:D/${MLIBDIR}}',
                      mk)
        # llvm-config's -L<dir> -lLLVM-23: the directory is a run path.
        t = meson.Target('prog', 'r')
        meson._link(t, {'name': 'r'}, ['-L' + root + '/usr/lib/llvm-23/lib',
                                       '-lLLVM-23'],
                    self.build, self.src, {}, sysroot=root)
        self.assertEqual(t.ldflags, ['-L@D/usr/lib/llvm-23/lib@MLIB@',
                                     '-Wl,-rpath,/usr/lib/llvm-23/lib@MLIB@'])
        self.assertEqual(t.syslibs, ['LLVM-23'])
        with self.assertRaises(meson.MesonError):
            meson._link(meson.Target('prog', 'q'), {'name': 'q'},
                        [root + '/usr/lib/libz.a'], self.build, self.src,
                        {}, sysroot=root)

    def test_installed_path_macro(self):
        # An installed library directory in a macro takes a compat
        # build's subdirectory; other installed paths stay.
        fl = meson._flags(['-DDEFAULT_BACKENDS_PATH="/usr/X11R7/lib/gbm"',
                           '-DDIRS="/usr/X11R7/etc/x:/usr/X11R7/share/x"',
                           '-DX="/usr/lib/llvm-23/lib/clang"'],
                          self.build, self.src, None, set(), set(), 't',
                          None, False)
        self.assertEqual(fl, [
            '-DDEFAULT_BACKENDS_PATH="/usr/X11R7/lib@MLIB@/gbm"',
            '-DDIRS="/usr/X11R7/etc/x:/usr/X11R7/share/x"',
            '-DX="/usr/lib/llvm-23/lib@MLIB@/clang"'])
        self.assertEqual(bsdmk._word(fl[0]),
                         "'-DDEFAULT_BACKENDS_PATH=\"/usr/X11R7/lib"
                         "${MLIBDIR:D/${MLIBDIR}}/gbm\"'")

    def test_kept_directory_search_order(self):
        # A kept directory holding a file of a source's name goes after
        # that source's directory.
        # (Another target's kept one.c would otherwise shadow this one.)
        t = meson.Target('lib', 'k')
        t.sources = [meson.Source('proj/a/one.c', 'one.c'),
                     meson.Source('@K/gen/x.c', 'x.c')]
        order = bsdmk.search_paths(t, self.src, kept={'gen/x.c', 'gen/one.c'})
        self.assertEqual(order['.c'], ['proj/a', '@K/gen'])

    def test_kept_and_import_time(self):
        a = self.ts['liba']
        self.assertEqual(a.kept, ['config.h', 'table.h'])
        self.assertEqual(a.built, [])
        self.assertEqual(a.importgen['table.h'],
                         'python3 @S/proj/gen.py @S/proj/table.def table.h')
        self.assertIn('-include@K/config.h', a.langflags['C'])

    def test_source_outside_its_directory(self):
        self.assertEqual([s.path for s in self.ts['libb'].sources],
                         ['proj/sub/b.c', 'proj/o/y.c'])

    def test_links(self):
        self.assertEqual(self.ts['libb'].libs, ['a'])
        self.assertEqual(self.ts['libb'].libkinds, {'a': 'so'})
        self.assertEqual(self.ts['prog'].libs, ['a'])
        for t in self.ts.values():
            for f in t.ldflags:
                self.assertFalse(f.startswith(('-Wl,-soname', '-Wl,-rpath',
                                               '-Wl,--start-group')), f)

    def test_makefile(self):
        a = self.ts['liba']
        mk = bsdmk.makefile(a, 'test', self.src)
        self.assertIn('-include${IMPORT_KEPTDIR}/config.h', mk)
        self.assertIn('\'-DPATH="/usr/share/x"\'', mk)
        self.assertNotIn('SHLIB_MAJOR', mk)
        self.assertIn('NOCLANGERROR=\tyes\n', mk)

    def test_whole_unversioned(self):
        w = self.ts['libw-1.2']
        self.assertEqual(w.sources, [])
        self.assertEqual(w.whole, ['c'])
        self.assertEqual((w.shlib_major, w.shlib_minor), ('0', '0'))
        self.assertTrue(w.unversioned)
        mk = bsdmk.makefile(w, 'test', self.src)
        self.assertIn('-Wl,--whole-archive ${.OBJDIR}/../libc/libc.a '
                      '-Wl,--no-whole-archive', mk)

    def test_module(self):
        m = self.ts['mod']
        self.assertTrue(m.module and m.shared and m.unversioned)
        self.assertEqual(bsdmk.dirname(m), 'mod')
        mk = bsdmk.makefile(m, 'test', self.src)
        self.assertIn('LIBISMODULE=\tyes\nLIB=\t\tmod\n', mk)

    def test_install_files(self):
        d, r = self.ts['install-devel'], self.ts['install-runtime']
        self.assertEqual(d.files, [('include/proj.h', '@K/proj.h'),
                                   ('include/proj/pub.h', '@S/proj/a/pub.h')])
        self.assertEqual(d.kept, ['proj.h'])
        # A file a custom target installs is made at import and kept.
        self.assertEqual(r.files, [('share/proj/proj.json', '@K/proj.json'),
                                   ('share/proj/table.def',
                                    '@S/proj/table.def')])
        self.assertEqual(r.kept, ['proj.json'])

    def test_version_script(self):
        class T:
            pass
        t = T()
        meson._link(t, {'name': 'v'},
                    ['-Wl,--version-script,/s/dist/x/v.ver', '-lm'],
                    '/b', '/s/dist', {})
        self.assertEqual(t.ldflags, ['-Wl,--version-script,@S/x/v.ver'])
        meson._link(t, {'name': 'v'},
                    ['-Wl,--version-script', '/s/dist/x/v.ver'],
                    '/b', '/s/dist', {})
        self.assertEqual(t.ldflags, ['-Wl,--version-script,@S/x/v.ver'])
        # Relative to the build directory, as meson writes them.
        meson._link(t, {'name': 'v'},
                    ['-Wl,--version-script', '../s/dist/x/v.ver'],
                    '/b', '/s/dist', {})
        self.assertEqual(t.ldflags, ['-Wl,--version-script,@S/x/v.ver'])
        # A file not of the sources (generated, in the sysroot), in
        # either form, or no file at all: refused, never dropped.
        for args in (['-Wl,--version-script,/b/gen.ver'],
                     ['-Wl,--version-script', '/b/gen.ver'],
                     ['-Wl,--version-script', 'gen.ver'],
                     ['-Wl,--dynamic-list', '/sysroot/usr/lib/x.list'],
                     ['-Wl,--version-script']):
            with self.assertRaises(meson.MesonError, msg=args):
                meson._link(t, {'name': 'v'}, args, '/b', '/s/dist', {},
                            sysroot='/sysroot')

    def test_macro_file(self):
        self.assertEqual(
            bsdmk._word('-DH="@K/gen/h.h"'),
            '-DH=\\"${IMPORT_KEPTDIR}/gen/h.h\\"')
        self.assertEqual(bsdmk._word('-DV="1.0"'), "'-DV=\"1.0\"'")

    def test_closure_by_id(self):
        ts = meson.read(self.build, self.src, warn=lambda m: None,
                        targets=['w-1.2'])
        self.assertEqual(sorted(ts), ['install-devel', 'install-runtime',
                                      'libc', 'libw-1.2'])
        with self.assertRaises(meson.MesonError):
            meson.read(self.build, self.src, warn=lambda m: None,
                       targets=['dup'])

    def test_closure(self):
        ts = meson.read(self.build, self.src, warn=lambda m: None,
                        targets=['b'])
        self.assertEqual(sorted(ts), ['install-devel', 'install-runtime',
                                      'liba', 'libb'])


if __name__ == '__main__':
    unittest.main()
