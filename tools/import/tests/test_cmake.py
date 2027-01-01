"""Tests for the CMake reader and the BSD make emitter, on a small CMake
project configured and built in a temporary directory.

    python3 -m unittest discover -s tools/import/tests
"""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from nbimport import bsdmk, cmake, ninjagraph         # noqa: E402
from nbimport.desc import Rule, Source, Target         # noqa: E402

# The project sits in up/proj, so sources are read relative to the
# project's top while the source root is up/.
FILES = {
    'proj/CMakeLists.txt': '''
cmake_minimum_required(VERSION 3.20)
project(proj C CXX)
configure_file(conf.h.in ${CMAKE_BINARY_DIR}/inc/conf.h)
configure_file(pub/pub.h ${CMAKE_BINARY_DIR}/inc/pub.h COPYONLY)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/inc/table.h
  COMMAND gen ${CMAKE_SOURCE_DIR}/table.def -o table.h -d table.h.d
  WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/inc
  DEPENDS gen ${CMAKE_SOURCE_DIR}/table.def
  DEPFILE ${CMAKE_BINARY_DIR}/inc/table.h.d)
add_custom_target(table DEPENDS ${CMAKE_BINARY_DIR}/inc/table.h)

add_executable(gen gen/gen.c)

add_library(objs OBJECT o/x.c)
target_compile_definitions(objs PRIVATE OBJS_ONLY)
set_target_properties(objs PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(a_static STATIC a/one.c a/two.c b/two.c $<TARGET_OBJECTS:objs>)
add_library(a_shared SHARED a/one.c a/two.c b/two.c $<TARGET_OBJECTS:objs>)
foreach(t a_static a_shared)
  target_include_directories(${t} PRIVATE ${CMAKE_BINARY_DIR}/inc)
  target_compile_definitions(${t} PRIVATE A_LIB)
  set_target_properties(${t} PROPERTIES OUTPUT_NAME a)
  add_dependencies(${t} table)
endforeach()
set_target_properties(a_shared PROPERTIES VERSION 3.1 SOVERSION 3)
set_source_files_properties(a/one.c PROPERTIES COMPILE_OPTIONS -DONE_ONLY)

add_subdirectory(sub)

# A library whose static form carries another's objects, and whose
# shared form names it through a linker script (libc++ and libc++abi).
add_library(eabi OBJECT e/abi.c)
target_compile_definitions(eabi PRIVATE EABI)
set_target_properties(eabi PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(e_static STATIC e/e.c $<TARGET_OBJECTS:eabi>)
add_library(e_shared SHARED e/e.c)
set_target_properties(e_static e_shared PROPERTIES OUTPUT_NAME e)
set_target_properties(e_shared PROPERTIES VERSION 2.0 SOVERSION 2)

add_executable(prog main.cc)
target_link_libraries(prog a_static m)

# A tool that links a_static makes libc's header: asking for c and
# a_shared reads a_static in a later pass than a_shared.
add_executable(gen2 gen/gen.c)
target_link_libraries(gen2 a_static)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/inc/ctab.h
  COMMAND gen2 ${CMAKE_SOURCE_DIR}/table.def -o ctab.h -d ctab.h.d
  WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/inc
  DEPENDS gen2 ${CMAKE_SOURCE_DIR}/table.def
  DEPFILE ${CMAKE_BINARY_DIR}/inc/ctab.h.d)
add_custom_target(ctab DEPENDS ${CMAKE_BINARY_DIR}/inc/ctab.h)
add_library(c STATIC c/c.c)
target_include_directories(c PRIVATE ${CMAKE_BINARY_DIR}/inc)
target_include_directories(c SYSTEM PRIVATE sys)
add_dependencies(c ctab)
# Files for installing, as clang's resource headers: a copy of a source
# file and a copy of a built one.
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/res/pub.h
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_SOURCE_DIR}/pub/pub.h ${CMAKE_BINARY_DIR}/res/pub.h
  DEPENDS ${CMAKE_SOURCE_DIR}/pub/pub.h)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/res/ctab.h
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_BINARY_DIR}/inc/ctab.h ${CMAKE_BINARY_DIR}/res/ctab.h
  DEPENDS ${CMAKE_BINARY_DIR}/inc/ctab.h)
add_library(res INTERFACE ${CMAKE_BINARY_DIR}/res/pub.h
  ${CMAKE_BINARY_DIR}/res/ctab.h)
# One source compiled under other names (compiler-rt's outline atomics).
foreach(n 1 2)
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/named/n${n}.c
    COMMAND ${CMAKE_COMMAND} -E create_symlink
      ${CMAKE_SOURCE_DIR}/o/n.c ${CMAKE_BINARY_DIR}/named/n${n}.c
    DEPENDS ${CMAKE_SOURCE_DIR}/o/n.c)
  set_source_files_properties(${CMAKE_BINARY_DIR}/named/n${n}.c
    PROPERTIES COMPILE_OPTIONS -DN=${n})
endforeach()
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/named)
add_library(n STATIC ${CMAKE_BINARY_DIR}/named/n1.c
  ${CMAKE_BINARY_DIR}/named/n2.c)
''',
    'proj/c/c.c': '#include "ctab.h"\n#include <sysh.h>\n'
                  'const char *c(void) { return TABLE; }\n',
    'proj/sys/sysh.h': '#define SYSH 1\n',
    'proj/sub/CMakeLists.txt': 'add_library(d STATIC d.c ../o/y.c)\n',
    'proj/sub/d.c': 'int d(void) { return 4; }\n',
    'proj/o/y.c': 'int y(void) { return 5; }\n',
    'proj/conf.h.in': '#define CONF 1\n',
    'proj/pub/pub.h': '#define PUB 1\n',
    'proj/table.def': 'seven\n',
    'proj/gen/gen.c': r'''#include <stdio.h>
int main(int argc, char **argv) {
    FILE *in = fopen(argv[1], "r"), *out = fopen(argv[3], "w"),
         *dep = fopen(argv[5], "w");
    char w[64];
    if (!in || !out || !dep || fscanf(in, "%63s", w) != 1) return 1;
    fprintf(out, "#define TABLE \"%s\"\n", w);
    fprintf(dep, "%s: %s\n", argv[3], argv[1]);
    return 0;
}
''',
    'proj/o/n.c': '#if N == 1\nint n1(void) { return 1; }\n#else\n'
                  'int n2(void) { return 2; }\n#endif\n',
    'proj/o/x.c': 'int x(void) { return 1; }\n',
    'proj/a/one.c': '#include "conf.h"\n#include "pub.h"\n'
                    'int one(void) { return CONF + PUB; }\n',
    'proj/a/two.c': '#include "table.h"\n'
                    'const char *two(void) { return TABLE; }\n',
    'proj/b/two.c': 'int two_b(void) { return 2; }\n',
    'proj/e/e.c': 'int e(void) { return 5; }\n',
    'proj/e/abi.c': 'int eabi(void) { return 6; }\n',
    'proj/main.cc': 'extern "C" int one(void);\n'
                    'int main() { return one() - 2; }\n',
}


def tools():
    return all(shutil.which(t) for t in ('cmake', 'ninja', 'cc', 'c++'))


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as f:
        f.write(data)


@unittest.skipUnless(tools(), 'needs cmake, ninja, cc, c++')
class CMakeTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.src = os.path.join(cls.tmp, 'up')
        cls.build = os.path.join(cls.tmp, 'build')
        for name, data in FILES.items():
            write(os.path.join(cls.src, name), data)
        cmake.query_dir(cls.build)
        run = dict(stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                   check=True)
        subprocess.run(['cmake', '-G', 'Ninja', '-S',
                        os.path.join(cls.src, 'proj'), '-B', cls.build,
                        '-DCMAKE_BUILD_TYPE=Release'], **run)
        subprocess.run(['ninja', '-C', cls.build], **run)
        # What libc++'s build makes of its link name.
        os.unlink(os.path.join(cls.build, 'libe.so'))
        write(os.path.join(cls.build, 'libe.so'), 'INPUT(libe.so.2 -leabi)\n')
        cls.ts = cmake.read(cls.build, cls.src)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp)

    def test_targets(self):
        self.assertEqual(sorted(self.ts), ['gen', 'gen2', 'liba', 'libc', 'libd', 'libe',
                          'libn', 'prog'])

    def test_static_carries_another(self):
        e = self.ts['libe']
        self.assertTrue(e.static and e.shared)
        only = [s.path for s in e.sources if s.static_only]
        self.assertEqual(only, ['proj/e/abi.c'])
        self.assertEqual(e.ldscript, ['-leabi'])
        mk = bsdmk.makefile(e, 'test', self.src)
        self.assertIn('SRCS+=\t\te.c\n', mk)
        self.assertIn('STATICSRCS+=\tabi.c\n', mk)
        self.assertNotIn('SRCS+=\t\tabi.c', mk)
        self.assertIn('SHLIB_LDSCRIPT_INPUTS=\t-leabi\n', mk)
        self.assertIn('-DEABI', mk)

    def test_static_shared_merged(self):
        a = self.ts['liba']
        self.assertTrue(a.static and a.shared)
        self.assertEqual((a.shlib_major, a.shlib_minor), ('3', '1'))
        self.assertEqual(sorted(a.upstream_targets), ['a_shared', 'a_static'])
        self.assertNotIn('-fPIC', a.langflags['C'])

    def test_object_library_and_groups(self):
        a = self.ts['liba']
        x = [s for s in a.sources if s.path == 'proj/o/x.c'][0]
        self.assertEqual(x.owner, 'objs')
        self.assertNotEqual(x.group, 'C')       # flags of its own set
        self.assertIn('-DOBJS_ONLY', a.langflags[x.group])
        self.assertIn('-DA_LIB', a.langflags['C'])

    def test_per_source_flags(self):
        one = [s for s in self.ts['liba'].sources
               if s.path == 'proj/a/one.c'][0]
        self.assertEqual(one.flags, ['-DONE_ONLY'])

    def test_made(self):
        # A header whose rule is the Makefile.inc's.
        a = cmake.read(self.build, self.src, targets=['a_static'],
                       made=['inc/t*.h'])['liba']
        self.assertEqual((a.made, a.rules), (['inc/table.h'], []))
        mk = bsdmk.makefile(a, 'test', self.src)
        self.assertIn('DPSRCS+=\tinc/table.h\n', mk)
        self.assertNotIn('IMPORT_TOOL', mk)

    def test_source_under_other_names(self):
        srcs = self.ts['libn'].sources
        self.assertEqual([(x.path, x.name) for x in srcs],
                         [('proj/o/n.c', 'n1.c'), ('proj/o/n.c', 'n2.c')])
        for x, n in zip(srcs, '12'):
            self.assertIn('-DN=' + n, self.ts['libn'].langflags[x.group])

    def test_link_order(self):
        # ninja links the object library's objects first; the file API
        # lists them last.  The shared library is versioned, so its
        # order comes through the symlink edge to liba.so.3.1.
        self.assertEqual([s.path for s in self.ts['liba'].sources],
                         ['proj/o/x.c', 'proj/a/one.c', 'proj/a/two.c',
                          'proj/b/two.c'])

    def test_source_outside_its_directory(self):
        # CMake names its object sub/CMakeFiles/d.dir/__/o/y.c.o.
        self.assertEqual([s.path for s in self.ts['libd'].sources],
                         ['proj/sub/d.c', 'proj/o/y.c'])

    def test_pair_across_passes(self):
        # prog is read first; its pair a_static/a_shared comes in a
        # later pass (through gen's rule): still one merged library.
        ts = cmake.read(self.build, self.src, targets=['c', 'a_shared'])
        a = ts['liba']
        self.assertTrue(a.static and a.shared)
        self.assertEqual(sorted(a.upstream_targets), ['a_shared', 'a_static'])

    def test_lib_kinds(self):
        p = self.ts['prog']
        self.assertEqual(p.libkinds, {'a': 'a'})
        mk = bsdmk.makefile(p, 'test', self.src)
        self.assertIn('LDADD+=\t\t${.OBJDIR}/../liba/liba.a\n', mk)

    def test_system_include(self):
        c = self.ts['libc']
        self.assertIn('-isystemproj/sys', c.langflags['C'])
        self.assertIn('-isystem${IMPORT_SRCDIR}/proj/sys',
                      bsdmk.makefile(c, 'test', self.src))

    def test_kept_copied_built(self):
        a = self.ts['liba']
        self.assertEqual(a.kept, ['inc/conf.h', 'inc/pub.h'])
        self.assertEqual(a.built, ['inc/table.h'])
        self.assertIn('-I@O/inc', a.langflags['C'])
        self.assertIn('-I@K/inc', a.langflags['C'])

    def test_rule(self):
        r = self.ts['liba'].rules[0]
        self.assertEqual(r.tool, 'gen')
        self.assertEqual(r.cwd, 'inc')
        self.assertEqual(r.args, ['@S/proj/table.def', '-o', 'table.h'])
        self.assertEqual(r.inputs, ['@S/proj/table.def'])

    def test_links(self):
        p = self.ts['prog']
        self.assertEqual(p.libs, ['a'])
        self.assertEqual(p.syslibs, ['m'])
        self.assertEqual(p.linklang, 'CXX')

    def test_targets_closure(self):
        ts = cmake.read(self.build, self.src, targets=['prog'])
        self.assertEqual(sorted(ts), ['gen', 'liba', 'prog'])
        ts = cmake.read(self.build, self.src, targets=['c'])
        self.assertEqual(sorted(ts), ['gen', 'gen2', 'liba', 'libc'])
        ts = cmake.read(self.build, self.src, targets=['gen'])
        self.assertEqual(sorted(ts), ['gen'])

    def test_makefile(self):
        a = self.ts['liba']
        mk = bsdmk.makefile(a, 'test', self.src)
        self.assertIn('LIB=\t\ta\n', mk)
        self.assertNotIn('SHLIB_MAJOR', mk)
        self.assertIn("# Upstream's version: 3.1;", mk)
        self.assertIn('major=3\nminor=1\n', bsdmk.shlib_version(a, 'test'))
        self.assertIn('LIBKEEPORDER=\tyes\n', mk)
        self.assertIn('NOCLANGERROR=\tyes\n', mk)
        self.assertIn('SRCS+=\t\tb_two.c\n', mk)
        self.assertIn('CPPFLAGS.b_two.c+=\t-I${IMPORT_SRCDIR}\n', mk)
        self.assertIn('COPTS.one.c+=\t', mk)
        self.assertIn('CPPFLAGS.one.c+=\t-DONE_ONLY\n', mk)
        self.assertIn('inc/table.h: ${IMPORT_SRCDIR}/proj/table.def '
                      '${IMPORT_TOOL.gen}\n', mk)
        self.assertIn('\tcd ${.OBJDIR}/inc && ${IMPORT_TOOL.gen} '
                      '${IMPORT_SRCDIR}/proj/table.def -o table.h\n', mk)
        self.assertIn('DPSRCS+=\tinc/table.h\n', mk)
        self.assertEqual(bsdmk.wrappers(a, 'test')['b_two.c'].splitlines()[-1],
                         '#include "proj/b/two.c"')
        self.assertIn('HOSTPROG=\tprog\n',
                      bsdmk.makefile(self.ts['prog'], 'test', self.src,
                                     host=True))

    def test_files_target(self):
        self.assertNotIn('res', self.ts)        # only when asked for
        ts = cmake.read(self.build, self.src, targets=['res'])
        t = ts['res']
        self.assertEqual(t.kind, 'files')
        self.assertEqual(t.files, [('res/ctab.h', '@B/inc/ctab.h'),
                                   ('res/pub.h', '@S/proj/pub/pub.h')])
        self.assertEqual(t.built, ['inc/ctab.h'])
        self.assertEqual([r.tool for r in t.rules], ['gen2'])
        self.assertIn('gen2', ts)
        text = bsdmk.makefile(t, 'test', self.src, host=True)
        self.assertIn('install-files: .PHONY realall', text)
        self.assertIn('\tmkdir -p ${IMPORT_FILES_PREFIX}/res', text)
        self.assertIn('${IMPORT_INSTALL_FILE} ${IMPORT_SRCDIR}/proj/pub/'
                      '${f} ${IMPORT_FILES_PREFIX}/res/${f}', text)
        self.assertIn('${IMPORT_INSTALL_FILE} ${.OBJDIR}/inc/${f} '
                      '${IMPORT_FILES_PREFIX}/res/${f}', text)

    def test_subdirs(self):
        self.assertEqual(bsdmk.subdirs(self.ts),
                         'SUBDIR=\tlibd libe gen libn .WAIT liba .WAIT gen2 prog .WAIT libc')


class EmitterTest(unittest.TestCase):

    def setUp(self):
        self.tmp = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def tree(self, *paths):
        for p in paths:
            write(os.path.join(self.tmp, p), '')

    def lib(self, *paths):
        t = Target('lib', 'x')
        for p in paths:
            s = Source(p, os.path.basename(p))
            s.lang = s.group = 'C'
            t.sources.append(s)
        return t

    def test_shadowing_orders_directories(self):
        # generic floatdidf.c is shadowed by x86_64's; i386's .S files
        # must not be found for generic .c sources.
        self.tree('b/floatdidf.c', 'b/ashldi3.c', 'b/x86_64/floatdidf.c',
                  'b/i386/ashldi3.S', 'b/i386/fp_mode.c')
        t = self.lib('b/ashldi3.c', 'b/x86_64/floatdidf.c',
                     'b/i386/fp_mode.c')
        order = bsdmk.search_paths(t, self.tmp)
        self.assertEqual(list(order), ['.c'])
        self.assertLess(order['.c'].index('b/x86_64'), order['.c'].index('b'))

    def test_fragment(self):
        self.tree('b/floatdidf.c', 'b/absvdi2.c', 'b/x86_64/floatdidf.c',
                  'b/x86_64/floatundidf.S')
        t = self.lib('b/absvdi2.c', 'b/x86_64/floatdidf.c')
        t.sources.append(Source('b/x86_64/floatundidf.S', 'floatundidf.S',
                                lang='ASM', group='ASM'))
        t.sources[0].flags = ['-DONE', '-O1']
        t.langflags = {'C': ['-DHIDE', '-Iinc', '-O3'],
                       'ASM': ['-DHIDE']}
        text = bsdmk.fragment(t, 'gen', self.tmp, 'BI')
        self.assertIn('BI_PATH.S=\t${BI_SRCDIR}/b/x86_64\n', text)
        self.assertIn('BI_PATH.c=\t${BI_SRCDIR}/b/x86_64 ${BI_SRCDIR}/b\n',
                      text)
        self.assertIn('BI_SRCS+=\tabsvdi2.c\nBI_SRCS+=\tfloatdidf.c\n'
                      'BI_SRCS+=\tfloatundidf.S\n', text)
        self.assertIn('BI_C_CPPFLAGS=\t-DHIDE -I${BI_SRCDIR}/inc\n'
                      'BI_C_COPTS=\t-O3\n', text)
        self.assertIn('BI_SET.floatundidf.S=\tASM\n', text)
        self.assertIn('BI_CPPFLAGS.absvdi2.c=\t-DONE\n'
                      'BI_COPTS.absvdi2.c=\t-O1\n', text)
        self.assertNotIn('.include', text)

    def test_fragment_renamed_source(self):
        self.tree('b/lse.S')
        t = Target('lib', 'x')
        t.sources.append(Source('b/lse.S', 'cas1.S', lang='ASM',
                                group='ASM'))
        t.sources[0].flags = ['-DL_cas']
        t.langflags = {'ASM': ['-I@T/other/dist/include']}
        text = bsdmk.fragment(t, 'gen', self.tmp, 'BI')
        self.assertIn('BI_SRCS+=\tcas1.S\n', text)
        self.assertIn('BI_FILE.cas1.S=\tb/lse.S\n', text)
        self.assertIn('-I${NETBSDSRCDIR}/other/dist/include', text)

    def test_fragment_sources_only(self):
        self.tree('b/a.c')
        t = self.lib('b/a.c')
        t.built = ['gen.h']
        t.rules = [Rule(['gen.h'], 'gen', '', [])]
        with self.assertRaises(bsdmk.EmitError):
            bsdmk.fragment(t, 'gen', self.tmp, 'BI')

    def test_earlier_suffix_refused(self):
        self.tree('d/foo.S', 'd/foo.c')
        t = self.lib('d/foo.c')
        t.sources.append(Source('d/bar.S', 'bar.S', lang='ASM', group='ASM'))
        with self.assertRaises(bsdmk.EmitError):
            bsdmk.search_paths(t, self.tmp)

    def test_no_order(self):
        self.tree('p/a.c', 'p/b.c', 'q/a.c', 'q/b.c')
        t = self.lib('p/a.c', 'q/b.c')
        with self.assertRaises(bsdmk.EmitError):
            bsdmk.search_paths(t, self.tmp)

    def test_subdirs_cycle_and_missing(self):
        a, b = Target('lib', 'a'), Target('lib', 'b')
        a.libs, b.libs = ['b'], ['a']
        with self.assertRaises(bsdmk.EmitError):
            bsdmk.subdirs({'liba': a, 'libb': b})
        b.libs = ['c']
        with self.assertRaises(bsdmk.EmitError):
            bsdmk.subdirs({'liba': a, 'libb': b})

    def test_external_lib(self):
        a = Target('lib', 'a')
        p = Target('prog', 'p')
        p.libs = ['a', 'z']
        with self.assertRaises(bsdmk.EmitError):
            bsdmk.subdirs({'liba': a, 'p': p})
        self.assertEqual(bsdmk.subdirs({'liba': a, 'p': p}, {'z'}),
                         'SUBDIR=\t%s .WAIT %s' % (bsdmk.dirname(a),
                                                   bsdmk.dirname(p)))
        p.linklang = 'C'
        text = bsdmk.makefile(p, 'test', self.tmp, host=True,
                              external={'z'})
        self.assertIn('LDADD+=\t\t${IMPORT_LIB.z}\n', text)
        self.assertIn('DPADD+=\t\t${IMPORT_LIB.z}\n', text)
        self.assertIn('/liba.a\n', text)

    def test_stem_clash(self):
        t = self.lib('a/f.c')
        t.sources.append(Source('b/f.S', 'f.S', lang='ASM', group='ASM'))
        bsdmk.rename(t)
        self.assertEqual([s.name for s in t.sources], ['f.c', 'b_f.S'])
        t = self.lib('a/f.c')
        t.sources.append(Source('b/f.s', 'f.s', lang='ASM', group='ASM'))
        with self.assertRaises(bsdmk.EmitError):
            bsdmk.rename(t)

    def test_ninja_and_shell_escapes(self):
        # As CMake writes a run path for Ninja: $ doubled, \$ quoted.
        f = '-Wl,-rpath,"\\$$ORIGIN/../lib:/b/lib:"'
        t, = cmake._tokens(f)
        self.assertEqual(t, '-Wl,-rpath,$ORIGIN/../lib:/b/lib:')
        self.assertEqual(cmake._rpath(t, '/b'), '-Wl,-rpath,$ORIGIN/../lib')
        self.assertIsNone(cmake._rpath('-Wl,-rpath,/b/lib', '/b'))
        # An empty element (the current directory) goes too, whatever
        # else the list holds.
        self.assertEqual(cmake._rpath('-Wl,-rpath,/usr/X11R7/lib:', '/b'),
                         '-Wl,-rpath,/usr/X11R7/lib')
        self.assertEqual(bsdmk._quote(cmake._rpath(t, '/b')),
                         "'-Wl,-rpath,$$ORIGIN/../lib'")

    def test_sysroot_paths(self):
        # A run path into the sysroot is the installed system's, once.
        self.assertEqual(cmake._rpath('-Wl,-rpath,/dd/usr/lib/x:/usr/lib/x',
                                      '/b', '/dd'),
                         '-Wl,-rpath,/usr/lib/x')
        self.assertEqual(bsdmk._rulearg('-I@D/usr/include', None),
                         '-I${DESTDIR}/usr/include')

    def test_rule_made_and_copied(self):
        # Made under one name and copied to another: made under the
        # latter.
        answers = {
            ('-t', 'commands', '-s', 'inc/api.h'):
                'cd /b && /usr/bin/cmake -E copy_if_different '
                '/b/gen/API.h /b/inc/api.h',
            ('-t', 'commands', '-s', 'gen/API.h'):
                '/b/bin/tblgen -o gen/API.h',
            ('-t', 'deps', 'gen/API.h'): '',
            ('-t', 'query', 'gen/API.h'): '',
        }
        with mock.patch.object(ninjagraph, '_ninja',
                               lambda b, *a: answers[a]):
            r = ninjagraph._rule('/b', '/s', 'inc/api.h',
                                 {'/b/bin/tblgen': 'tblgen'})
        self.assertEqual(r.outputs, ['inc/api.h'])
        self.assertIn('inc/api.h', r.args)
        self.assertNotIn('gen/API.h', r.args)

    def test_cxx_program(self):
        t = Target('prog', 'p')
        s = Source('p.cpp', 'p.cpp'); s.lang = s.group = 'CXX'
        t.sources, t.linklang = [s], 'CXX'
        self.assertIn('PROG_CXX=\tp\n', bsdmk.makefile(t, 'test', self.tmp))
        self.assertIn('HOSTPROG=\tp\n',
                      bsdmk.makefile(t, 'test', self.tmp, host=True))

    def test_whole_archive(self):
        t = self.lib('a.c')
        t.shared, t.static = True, False
        t.libs, t.libkinds, t.whole = ['P', 'Q', 'P'], {'P': 'a', 'Q': 'a'}, ['P']
        mk = bsdmk.makefile(t, 'test', self.tmp)
        self.assertEqual(mk.count('libP.a'), 2)     # LDADD and DPADD once
        self.assertIn('LDADD+=\t\t-Wl,--whole-archive '
                      '${.OBJDIR}/../libP/libP.a -Wl,--no-whole-archive\n', mk)
        self.assertIn('LDADD+=\t\t${.OBJDIR}/../libQ/libQ.a\n', mk)

    def test_wrapper_name_from_more_of_the_path(self):
        # clang-cpp: three FrontendActions.cpp, two of them in a
        # directory named Frontend.
        t = self.lib('lib/Frontend/Rewrite/FA.cpp')
        for p in ('lib/Frontend/FA.cpp',
                  'lib/StaticAnalyzer/Frontend/FA.cpp'):
            t.sources.append(Source(p, 'FA.cpp', lang='CXX', group='CXX'))
        bsdmk.rename(t)
        self.assertEqual([s.name for s in t.sources],
                         ['FA.cpp', 'Frontend_FA.cpp',
                          'StaticAnalyzer_Frontend_FA.cpp'])

    def test_rule_with_two_outputs(self):
        t = self.lib()
        t.built = ['x.h', 'x.inc']
        t.rules = [Rule(['x.h', 'x.inc'], 'gen', '.', [], [])]
        mk = bsdmk.makefile(t, 'test', self.tmp)
        self.assertIn('x.inc: x.h\n', mk)
        self.assertIn('x.h:  ${IMPORT_TOOL.gen}\n', mk)

    def test_made_source(self):
        # By its name alone, in the objdir: no search path finds it.
        t = self.lib()
        src = Source('@O/gen/blob.cpp', 'blob.cpp')
        src.lang = src.group = 'CXX'
        t.langflags['CXX'] = []
        t.sources.append(src)
        t.built = t.made = ['gen/blob.cpp']
        mk = bsdmk.makefile(t, 'test', self.tmp)
        self.assertIn('SRCS+=\t\tblob.cpp\n', mk)
        self.assertIn('DPSRCS+=\tblob.cpp\n', mk)
        self.assertNotIn('.PATH', mk)

    def test_built_without_rule(self):
        t = self.lib()
        t.built = ['inc/t.h']
        with self.assertRaises(bsdmk.EmitError):
            bsdmk.makefile(t, 'test', self.tmp)
        t.rules = [Rule(['inc/t.h'], 'gen', 'inc', [], [])]
        bsdmk.makefile(t, 'test', self.tmp)


class SysrootFlagTest(unittest.TestCase):

    def test_flags(self):
        def f(t):
            return cmake._sysroot_flag(t, '/dd')
        self.assertEqual(f('-I/dd/usr/X/include'), ['-I@D/usr/X/include'])
        self.assertEqual(f('-L/dd/usr/X/lib'),
                         ['-L@D/usr/X/lib', '-Wl,-rpath,/usr/X/lib'])
        self.assertEqual(f('-Wl,-rpath,/dd/usr/X/lib'),
                         ['-Wl,-rpath,/usr/X/lib'])
        self.assertEqual(f('-Wl,-rpath,/usr/X/lib'),
                         ['-Wl,-rpath,/usr/X/lib'])
        self.assertEqual(f('-I/ddd/x'), ['-I/ddd/x'])
        self.assertEqual(cmake._sysroot_flag('-I/x', None), ['-I/x'])


class RuleArgsTest(unittest.TestCase):

    def test_args(self):
        f = cmake._rule_args
        b, s = '/b', '/s'
        self.assertEqual(f(['-I', '/s/inc', '-I/b/x', '-d', '/b/x/o.d',
                            '--depfile=/b/x/o.d', 'in.td'],
                           '/b/x', '/b/x/o.d', b, s, 'x/o.inc'),
                         ['-I', '@S/inc', '-I@B/x', 'in.td'])
        self.assertEqual(f(['-MF/b/x/o.d', '--root=/s/a'], '/b/x',
                           '/b/x/o.d', b, s, 'x/o'), ['--root=@S/a'])
        with self.assertRaises(cmake.CMakeError):
            f(['/usr/share/x'], '/b', None, b, s, 'o')


class RuleArgEmitTest(unittest.TestCase):

    def test_joined_markers(self):
        t = Target('lib', 'x')
        t.kept = ['inc/k.h']
        f = bsdmk._rulearg
        self.assertEqual(f('-iquote@S/proj', t), '-iquote${IMPORT_SRCDIR}/proj')
        self.assertEqual(f('--td-dir=@S/p', t), '--td-dir=${IMPORT_SRCDIR}/p')
        self.assertEqual(f('-I=@S/p', t), '-I=${IMPORT_SRCDIR}/p')
        self.assertEqual(f('@B/inc/k.h', t), '${IMPORT_KEPTDIR}/inc/k.h')
        with self.assertRaises(bsdmk.EmitError):
            f('x@S/p', t)


class WordTest(unittest.TestCase):

    def test_quoting(self):
        f = bsdmk._word
        self.assertEqual(f('-DT="/usr/share/x.ids"'),
                         '\'-DT="/usr/share/x.ids"\'')
        self.assertEqual(f('-Wl,-rpath,$ORIGIN'), "'-Wl,-rpath,$$ORIGIN'")
        self.assertEqual(f('-Iinc'), '-I${IMPORT_SRCDIR}/inc')
        self.assertEqual(f('-O2'), '-O2')
        self.assertEqual(f('-DX="a#b"'), "'-DX=\"a\\#b\"'")
        self.assertEqual(bsdmk._rulearg('-Ifoo', Target('lib', 'x')), '-Ifoo')


class LinkOrderTest(unittest.TestCase):

    def test_last_occurrence(self):
        # llvm-tblgen links Support, TableGen, Support: TableGen needs
        # Support after it.
        f = cmake._extra
        self.assertEqual(f(['-a', '-b'], ['-a', '-x', '-b']), ['-x'])
        self.assertIsNone(f(['-a', '-b'], ['-a']))


if __name__ == '__main__':
    unittest.main()


class InstallScriptTest(unittest.TestCase):
    """Files upstream installs beside a files target's copies."""

    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp)
        self.src = os.path.join(self.tmp, 'src')
        self.b = os.path.join(self.tmp, 'b')
        os.makedirs(os.path.join(self.b, 'inc', 'v1'))
        os.makedirs(os.path.join(self.src, 'lib', 'include'))
        with open(os.path.join(self.b, 'inc', 'v1', 'site'), 'w') as f:
            f.write('configured\n')
        line = ('  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/'
                'include/v1" TYPE FILE PERMISSIONS OWNER_READ FILES '
                '"%s")\n')
        with open(os.path.join(self.b, 'cmake_install.cmake'), 'w') as f:
            f.write('if(CMAKE_INSTALL_COMPONENT STREQUAL "hdrs" OR '
                    'NOT CMAKE_INSTALL_COMPONENT)\n')
            f.write(line % os.path.join(self.src, 'lib/include/a'))
            f.write(line % os.path.join(self.src, 'lib/include/b'))
            f.write(line % os.path.join(self.b, 'inc/v1/site'))
            f.write('endif()\n')
            f.write('if(CMAKE_INSTALL_COMPONENT STREQUAL "other")\n')
            f.write(line % os.path.join(self.src, 'lib/include/z'))
            f.write('endif()\n')

    def test_install_files(self):
        f = cmake.install_files(self.b)
        self.assertEqual(sorted(f), ['hdrs', 'other'])
        self.assertEqual(f['hdrs']['include/v1/site'],
                         os.path.join(self.b, 'inc/v1/site'))

    def test_configured_files_join(self):
        t = Target('files', 'gen')
        t.files = [('include/v1/a', '@S/lib/include/a'),
                   ('include/v1/b', '@S/lib/include/b')]
        real = cmake._ninja
        cmake._ninja = lambda *a: ''
        try:
            cmake._installed_with(t, self.b, self.src)
        finally:
            cmake._ninja = real
        self.assertIn(('include/v1/site', '@K/inc/v1/site'), t.files)
        self.assertEqual(t.kept, ['inc/v1/site'])
        self.assertNotIn('include/v1/z', [d for d, _ in t.files])


    def test_multiline_files(self):
        # A long FILES list goes on, one file a line, to a line of
        # its own with the closing parenthesis.
        with open(os.path.join(self.b, 'cmake_install.cmake'), 'a') as f:
            f.write('if(CMAKE_INSTALL_COMPONENT STREQUAL "long")\n')
            f.write('  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/'
                    'include/l" TYPE FILE FILES\n')
            for n in ('a', 'b'):
                f.write('    "%s"\n' % os.path.join(self.src,
                                                    'lib/include', n))
            f.write('    )\n')
            f.write('endif()\n')
        f = cmake.install_files(self.b)
        self.assertEqual(sorted(f['long']), ['include/l/a', 'include/l/b'])

    def test_installed_where_upstream_installs(self):
        # The build copies a and b into include/v2, upstream installs
        # them from their sources into include/v1; c, which upstream
        # does not install, goes.
        t = Target('files', 'gen')
        t.files = [('include/v2/a', '@S/lib/include/a'),
                   ('include/v2/b', '@S/lib/include/b'),
                   ('include/v2/c', '@S/lib/include/c')]
        real = cmake._ninja
        cmake._ninja = lambda *a: ''
        try:
            cmake._installed_with(t, self.b, self.src)
        finally:
            cmake._ninja = real
        self.assertEqual(sorted(d for d, _ in t.files),
                         ['include/v1/a', 'include/v1/b', 'include/v1/site'])
        self.assertIn(('include/v1/a', '@S/lib/include/a'), t.files)


class RuntimeImportTest(unittest.TestCase):
    """What compiler-rt's runtimes need: tree paths in link flags,
    unversioned shared libraries, the monorepo links, output from the
    top of the tree."""

    def test_tree_flag(self):
        b, s = '/b', '/s'
        self.assertEqual(cmake._tree_flag(
            '-Wl,--version-script,/b/lib/asan/a.vers', b, s),
            '-Wl,--version-script,@K/lib/asan/a.vers')
        self.assertEqual(cmake._tree_flag(
            '-Wl,--dynamic-list=/s/x/list', b, s),
            '-Wl,--dynamic-list=@S/x/list')
        self.assertIsNone(cmake._tree_flag('-L/b/lib', b, s))

    def test_tree_flag_nested_source(self):
        # A source root inside the build tree is the source root.
        self.assertEqual(cmake._tree_flag(
            '-Wl,--version-script,/b/.m/v', '/b', '/b/.m'),
            '-Wl,--version-script,@S/v')

    def test_resolve(self):
        d = tempfile.mkdtemp()
        try:
            os.makedirs(os.path.join(d, 'src', 'lib'))
            os.makedirs(os.path.join(d, 'b', '.monorepo'))
            os.symlink(os.path.join(d, 'src'),
                       os.path.join(d, 'b', '.monorepo', 'rt'))
            b = os.path.join(d, 'b')
            self.assertEqual(
                cmake.resolve(os.path.join(b, '.monorepo/rt/lib'), b),
                os.path.realpath(os.path.join(d, 'src', 'lib')))
            self.assertEqual(cmake.resolve(os.path.join(b, 'x.o'), b),
                             os.path.join(b, 'x.o'))
        finally:
            shutil.rmtree(d)

    def test_resolve_directory_of_links(self):
        d = os.path.realpath(tempfile.mkdtemp())
        try:
            os.makedirs(os.path.join(d, 'src', 'lib', 'bi'))
            real = os.path.join(d, 'b', '.monorepo', 'rt')
            os.makedirs(real)
            os.symlink(os.path.join(d, 'src', 'lib'),
                       os.path.join(real, 'lib'))
            b = os.path.join(d, 'b')
            self.assertEqual(cmake.resolve(real, b), os.path.join(d, 'src'))
            self.assertEqual(
                cmake.resolve(os.path.join(real, 'lib', 'bi'), b),
                os.path.join(d, 'src', 'lib', 'bi'))
        finally:
            shutil.rmtree(d)

    def test_unversioned(self):
        t = Target('lib', 'clang_rt.asan-x86_64')
        t.shared, t.unversioned = True, True
        t.shlib_major, t.shlib_minor = '0', '0'
        t.dirsuffix = '-shared'
        self.assertEqual(bsdmk.dirname(t), 'libclang_rt.asan-x86_64-shared')
        v = bsdmk.shlib_version(t, 'vendor')
        self.assertIn('0.0 (upstream gives it no version)', v)
        self.assertIn('major=0', v)


    def test_subdirs_same_name(self):
        a = Target('lib', 'rt')
        a.static = True
        b = Target('lib', 'rt')
        b.shared, b.dirsuffix = True, '-shared'
        c = Target('lib', 'user')
        c.libs = ['rt']
        self.assertEqual(bsdmk.subdirs({'librt': a, 'librt-shared': b,
                                        'libuser': c}),
                         'SUBDIR=\tlibrt librt-shared .WAIT libuser')


class TopOutputTest(unittest.TestCase):

    def test_top_parsed(self):
        from nbimport import config
        c = config._cmake_configs({'cmake': {'x': {
            'source': 's', 'args': [], 'targets': ['t'],
            'output': 'external/bsd/x', 'top': True}}}, 'import.conf')
        self.assertTrue(c['x'].top)
        c = config._cmake_configs({'cmake': {'x': {
            'source': 's', 'args': [], 'targets': ['t'],
            'output': 'o'}}}, 'import.conf')
        self.assertFalse(c['x'].top)

    def test_top_with_merge(self):
        from nbimport import config
        c = config._cmake_configs({'cmake': {'x': {
            'source': 's', 'args': [], 'targets': ['t'], 'merge': True,
            'toolchain': 'netbsd.cmake', 'per_arch': ['a.h'],
            'output': 'external/bsd/x', 'top': True}}}, 'import.conf')
        self.assertTrue(c['x'].top and c['x'].merge)
