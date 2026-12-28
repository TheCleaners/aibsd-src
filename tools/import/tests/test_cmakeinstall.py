"""Tests for reading upstream's CMake install (nbimport.cmakeinstall)
and emitting it (bsdmk.install_lines, files targets)."""

import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from nbimport import bsdmk, cmakeinstall as ci          # noqa: E402
from nbimport.desc import Target                        # noqa: E402

PREFIX = '/opt/x'


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as f:
        f.write(text)


class PlanTest(unittest.TestCase):

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        b = self.b = os.path.join(self.tmp.name, 'build')
        s = self.s = os.path.join(self.tmp.name, 'src')
        write(os.path.join(s, 'inc/x/a.h'), '')
        write(os.path.join(s, 'inc/x/sub/b.h'), '')
        write(os.path.join(s, 'tool.sh'), '')
        write(os.path.join(b, 'bin/prog-1'), '')
        os.symlink('prog-1', os.path.join(b, 'bin/prog'))
        write(os.path.join(b, 'lib/libq.so.1'), '')
        write(os.path.join(b, 'cmake_install.cmake'), '''
if(CMAKE_INSTALL_COMPONENT STREQUAL "prog" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/bin" TYPE EXECUTABLE FILES
    "%(b)s/bin/prog-1"
    "%(b)s/bin/prog"
    )
  if(EXISTS "x")
    message("nested")
  endif()
endif()
if(CMAKE_INSTALL_COMPONENT STREQUAL "prog" OR NOT CMAKE_INSTALL_COMPONENT)
  install_symlink("prog++" "prog" "bin" "create_symlink")
endif()
if(CMAKE_INSTALL_COMPONENT STREQUAL "q" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE SHARED_LIBRARY FILES "%(b)s/lib/libq.so.1")
endif()
include("%(b)s/sub/cmake_install.cmake")
''' % {'b': b})
        # A project may give the prefix itself in a destination.
        write(os.path.join(b, 'sub/cmake_install.cmake'), '''
if(NOT DEFINED CMAKE_INSTALL_PREFIX)
  set(CMAKE_INSTALL_PREFIX "/opt/x")
endif()
if(CMAKE_INSTALL_COMPONENT STREQUAL "x-headers" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/include" TYPE DIRECTORY FILES "%(s)s/inc/x" FILES_MATCHING REGEX "/[^/]*\\\\.h$")
endif()
if(CMAKE_INSTALL_COMPONENT STREQUAL "tools" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "/opt/x/bin" TYPE PROGRAM RENAME "tool" FILES "%(s)s/tool.sh")
endif()
''' % {'s': s})
        write(os.path.join(b, 'install_manifest.txt'), '\n'.join(
            '/dest' + PREFIX + '/' + p for p in
            ['bin/prog-1', 'bin/prog', 'lib/libq.so.1', 'include/x/a.h',
             'include/x/sub/b.h', 'bin/tool']) + '\n')

    def tearDown(self):
        self.tmp.cleanup()

    def test_plan(self):
        p = ci.plan(self.b, PREFIX)
        self.assertEqual(p['bin/prog-1'][:2], ('prog', 'target'))
        self.assertEqual(p['bin/prog'], ('prog', 'link', 'prog-1'))
        self.assertEqual(p['bin/prog++'], ('prog', 'link', 'prog'))
        self.assertNotIn('bin/tool', ci.plan(self.b, PREFIX, ['bin/t*']))
        self.assertEqual(p['include/x/sub/b.h'],
                         ('x-headers', 'file',
                          os.path.join(self.s, 'inc/x/sub/b.h')))
        self.assertEqual(p['bin/tool'][:2], ('tools', 'program'))

    def test_unexplained_file_is_an_error(self):
        with open(os.path.join(self.b, 'install_manifest.txt'), 'a') as f:
            f.write('/dest%s/share/stray\n' % PREFIX)
        with self.assertRaises(ci.InstallError):
            ci.plan(self.b, PREFIX)

    def test_installed(self):
        p = ci.plan(self.b, PREFIX)
        raw = {'prog': {'type': 'EXECUTABLE',
                        'artifacts': [{'path': 'bin/prog'}]},
               'q': {'type': 'SHARED_LIBRARY',
                     'artifacts': [{'path': 'lib/libq.so.1'}]}}
        inst = ci.installed(p, raw, self.b)
        self.assertEqual(inst['prog']['name'], 'prog-1')
        self.assertEqual(sorted(inst['prog']['links']),
                         [('prog', 'prog-1'), ('prog++', 'prog')])
        self.assertEqual(inst['q']['dir'], 'lib')


class EmitTest(unittest.TestCase):

    def test_program(self):
        t = Target('prog', 'prog')
        t.installdir, t.installname = 'bin', 'prog-1'
        t.installnames = ['prog', 'prog++', 'prog-1']
        t.links = [('prog', 'prog-1'), ('prog++', 'prog')]
        self.assertEqual(bsdmk.install_lines(t), [
            'BINDIR=\t\t${IMPORT_INSTALL_PREFIX}/bin',
            'PROGNAME=\tprog-1',
            'SYMLINKS+=\tprog-1 ${BINDIR}/prog',
            'SYMLINKS+=\tprog ${BINDIR}/prog++'])

    def test_shared_library(self):
        t = Target('lib', 'q')
        t.shared, t.shlib_major, t.shlib_minor, t.shlib_teeny = \
            True, '23', '1', '7'
        t.installdir = 'lib'
        t.installnames = ['libq.so', 'libq.so.23.1', 'libq.so.23.1.7']
        t.links = [('libq.so', 'libq.so.23.1'),
                   ('libq.so.23.1', 'libq.so.23.1.7')]
        self.assertEqual(bsdmk.install_lines(t), [
            'LIBDIR=\t\t${IMPORT_INSTALL_PREFIX}/lib${MLIBDIR:D/${MLIBDIR}}',
            'MKPICINSTALL=\tno',
            'SYMLINKS+=\tlibq.so.23.1.7 ${LIBDIR}/libq.so.23.1'])

    def test_private_library(self):
        t = Target('lib', 'p')
        t.static, t.private = True, True
        self.assertEqual(bsdmk.install_lines(t), ['LIBISPRIVATE=\tyes'])

    def test_files_programs_and_renames(self):
        t = Target('files', 'install-tools')
        t.files = [('bin/tool', '@S/tool.sh'), ('share/a.txt', '@S/a.txt')]
        t.programs = ['bin/tool']
        mk = bsdmk.files_makefile(t, 'test', False)
        self.assertIn('\t${IMPORT_INSTALL_PROGRAM} ${IMPORT_SRCDIR}/tool.sh '
                      '${IMPORT_FILES_PREFIX}/bin/tool', mk)
        self.assertIn('\t${IMPORT_INSTALL_FILE} ${IMPORT_SRCDIR}/${f} '
                      '${IMPORT_FILES_PREFIX}/share/${f}', mk)

    def test_patched_files_are_installed_patched(self):
        t = Target('files', 'install-dev')
        t.files = [('include/a.h', '@S/a.h'), ('include/b.h', '@Q/b.h')]
        mk = bsdmk.files_makefile(t, 'test', False)
        self.assertIn('${IMPORT_SRCDIR}/${f} '
                      '${IMPORT_FILES_PREFIX}/include/${f}', mk)
        self.assertIn('${PATCHED_DIR}/${f} '
                      '${IMPORT_FILES_PREFIX}/include/${f}', mk)


if __name__ == '__main__':
    unittest.main()
