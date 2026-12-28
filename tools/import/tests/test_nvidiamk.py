"""Tests for the reader of NVIDIA's makefiles, on a small tree.

    python3 -m unittest discover -s tools/import/tests
"""

import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from nbimport import generate, nvidiamk               # noqa: E402
from nbimport.config import Project                   # noqa: E402

CONF = '''name = "nv"
title = "nv"
tag = "v1"
dist = "dist"

[paths]
"kernel-open" = "kernel-open"
"src" = "src"

[nvidia.replace]
"q.c" = "kernel-open/m/q.c"

[nvidia.modules.m]
srcs = "../../modules/m/srcs.mk"
list = "kernel-open/m/m-sources.Kbuild"
core = "src/m"
add = ["extra.c"]
exports = "kernel-open/m/a.c"
keep = ["other"]

[nvidia.modules.m.skip]
"tegra.c" = "Tegra"
'''

LIST = '''M_SOURCES ?=
M_SOURCES += m/a.c
M_SOURCES += m/q.c
# M_SOURCES += m/no.c
M_SOURCES += m/tegra.c
'''

MAKEFILE = '''OBJS = $(OUTPUTDIR)/c.o $(OUTPUTDIR)/d.o $(OUTPUTDIR)/id.o
CFLAGS = -Wall -O2 -fno-x -fy -fx -m64 -I inc -DP='"q.h"' -include inc/p.h
all: $(OBJS) $(OUTPUTDIR)/blob.xz
$(OUTPUTDIR)/c.o: c.c
\t$(CC) $(CFLAGS) -std=gnu11 -c $< -o $@ -MMD -MF x.d && sed x
$(OUTPUTDIR)/d.o: ../common/d.cpp
\t$(CC) $(CFLAGS) -DD=1 -std=gnu++14 -fno-rtti -c $< -o $@
$(OUTPUTDIR)/id.o:
\t$(CC) $(CFLAGS) -std=gnu11 -c $(OUTPUTDIR)/id.c -o $@
$(OUTPUTDIR)/blob.xz: blob.bin
\txz -ce < $< > $@
'''


@unittest.skipUnless(shutil.which('make'), 'needs GNU make')
class NvidiaTest(unittest.TestCase):

    def write(self, path, text=''):
        path = os.path.join(self.dir, path)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w') as f:
            f.write(text)

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = os.path.join(self.tmp.name, 'sys/ext/nv')
        self.write('import.conf', CONF)
        self.write('../../modules/m/srcs.mk')
        self.write('dist/version.mk', 'NVIDIA_VERSION = 1.2.3\n')
        self.write('dist/kernel-open/m/m-sources.Kbuild', LIST)
        self.write('dist/kernel-open/m/a.c',
                   'EXPORT_SYMBOL(f);\nNV_EXPORT_SYMBOL(g);\n')
        for f in ('q.c', 'extra.c', 'tegra.c'):
            self.write('dist/kernel-open/m/' + f)
        self.write('replaced/kernel-open/m/q.c')
        self.write('dist/src/m/Makefile', MAKEFILE)
        self.write('dist/src/m/c.c')
        self.write('dist/src/m/blob.bin')
        self.write('dist/src/common/d.cpp')

    def tearDown(self):
        self.tmp.cleanup()

    def srcs(self):
        (text,) = nvidiamk.outputs(Project(self.dir), 'test').values()
        return [' '.join(x.split()) for x in text.splitlines()]

    def test_lists(self):
        t = self.srcs()
        for line in ('NVIDIA_OPEN= ${S}/ext/nv',
                     'NV_VERSION= 1.2.3',
                     'NV_OPEN_SRCS+= a.c', 'NV_OPEN_SRCS+= q.c',
                     'NV_OPEN_SRCS+= extra.c',
                     'NV_CORE_SRCS+= c.c', 'NV_CORE_SRCS+= d.cpp',
                     'NV_CORE_BLOBS+= blob',
                     'NV_CORE_BLOB.blob= ${NVIDIA_OPEN}/dist/src/m/blob.bin',
                     'NV_KEEP+= other', 'NV_KEEP+= f', 'NV_KEEP+= g'):
            self.assertIn(line, t)
        text = '\n'.join(t)
        for name in ('tegra.c', 'no.c', 'id.c'):
            self.assertNotIn(name, text)

    def test_flags(self):
        t = self.srcs()
        self.assertEqual(
            [x.split(' ', 1)[1] for x in t if x.startswith('NV_CORE_CFLAGS')],
            # The last of -fno-x and -fx counts; warnings are ours.
            ['-O2', '-fy', '-fx', '-m64'])
        self.assertIn('NV_CORE_CPPFLAGS+= -I${NVIDIA_OPEN}/dist/src/m/inc', t)
        self.assertIn("NV_CORE_CPPFLAGS+= '-DP=\"q.h\"'", t)
        self.assertIn('NV_CORE_CPPFLAGS1+= -DD=1', t)
        self.assertIn('CPPFLAGS.d.cpp+= ${NV_CORE_CPPFLAGS1}', t)
        self.assertIn('NV_CORE_CXXSTD= -std=gnu++14 -fno-rtti', t)

    def test_replaced_first(self):
        paths = [x for x in self.srcs() if x.startswith('.PATH')]
        self.assertEqual(paths[0],
                         '.PATH: ${NVIDIA_OPEN}/replaced/kernel-open/m')

    def test_ambiguous(self):
        # c.c is also where the other sources are searched.
        self.write('dist/kernel-open/m/c.c')
        with self.assertRaises(nvidiamk.NvidiaError):
            self.srcs()

    def test_skip_unknown(self):
        self.write('import.conf', CONF + '"gone.c" = "?"\n')
        with self.assertRaises(nvidiamk.NvidiaError):
            self.srcs()

    def test_generate(self):
        p = Project(self.dir)
        self.assertEqual(len(generate.run(p, check=True)[0]), 1)
        self.assertEqual(len(generate.run(p)[0]), 1)
        self.assertEqual(generate.run(p, check=True)[0], [])


if __name__ == '__main__':
    unittest.main()
