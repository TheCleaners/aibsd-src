"""Tests for build switches in a meson configuration (import.conf's
[meson.<name>.switch.<MKVAR>], config.py) and what the emitter writes
for them (bsdmk.py).

    python3 -m unittest discover -s tools/import/tests
"""

import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from nbimport import bsdmk                            # noqa: E402
from nbimport.config import ConfigError, Project      # noqa: E402
from nbimport.desc import Source, Target              # noqa: E402

CONF = '''
name = "p"
title = "P"
dist = "dist"
[paths]
"src" = "src"
[meson.x]
source = "."
args = ["-Dcodecs=all"]
targets = ["v"]
output = "out"
%s
'''

SWITCH = '''
[meson.x.switch.MKP_CODECS]
sources = ["src/h264.c"]
[meson.x.switch.MKP_CODECS.flags]
"-DCODEC_H264=1" = "-DCODEC_H264=0"
'''


class SwitchConfigTest(unittest.TestCase):

    def setUp(self):
        self.tmp = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def project(self, switch):
        with open(os.path.join(self.tmp, 'import.conf'), 'w') as f:
            f.write(CONF % switch)
        return Project(self.tmp)

    def test_none(self):
        self.assertEqual(self.project('').meson['x'].switch, {})

    def test_read(self):
        self.assertEqual(self.project(SWITCH).meson['x'].switch, {
            'MKP_CODECS': {'flags': {'-DCODEC_H264=1': '-DCODEC_H264=0'},
                           'sources': ['src/h264.c'],
                           'targets': [], 'files': []}})

    def test_refused(self):
        for bad in (
                # Not an MK variable.
                SWITCH.replace('MKP_CODECS', 'CODECS'),
                # Switches nothing.
                '[meson.x.switch.MKP_CODECS]\n',
                # A flag that is the same both ways, and one that is
                # not a single plain word.
                SWITCH.replace('H264=0', 'H264=1'),
                SWITCH.replace('H264=0"', 'H264=0 -DX"'),
                SWITCH.replace('"-DCODEC_H264=1"', '"-O2"'),
                # A source outside the tree.
                SWITCH.replace('src/h264.c', '../h264.c'),
                # Unknown key.
                SWITCH.replace('sources', 'other'),
                # One source under two switches.
                SWITCH + '[meson.x.switch.MKP_OTHER]\n'
                         'sources = ["src/h264.c"]\n'):
            with self.assertRaises(ConfigError, msg=bad):
                self.project(bad)


class SwitchEmitTest(unittest.TestCase):

    def setUp(self):
        bsdmk.SWITCHES = {
            'MKP_CODECS': {'flags': {'-DCODEC_H264=1': '-DCODEC_H264=0'},
                           'sources': ['src/h264.c', 'src/hevc.c']}}
        bsdmk.SWITCH_USED = set()

    def tearDown(self):
        bsdmk.SWITCHES = {}
        bsdmk.SWITCH_USED = set()

    def target(self):
        t = Target('lib', 'v')
        t.static = True
        t.langflags = {'C': ['-DA', '-DCODEC_H264=1', '-DCODEC_AV1=1',
                             '-O2']}
        for n in ('a.c', 'h264.c', 'hevc.c', 'av1.c'):
            t.sources.append(Source('src/' + n, n, [], lang='C', group='C'))
        return t

    def test_makefile(self):
        mk = bsdmk.makefile(self.target(), 'test', '/nonexistent')
        # Sources in upstream's order, the switch's inside its
        # condition; the others are not conditional.
        self.assertIn('SRCS+=\t\ta.c\n'
                      '.if ${MKP_CODECS:Uyes} != "no"\n'
                      'SRCS+=\t\th264.c\n'
                      'SRCS+=\t\thevc.c\n'
                      '.endif\n'
                      'SRCS+=\t\tav1.c\n', mk)
        # The flag in its place, with both values.
        self.assertIn('UPSTREAM_C_CPPFLAGS=\t-DA '
                      '${${MKP_CODECS:Uyes} != "no":?-DCODEC_H264=1'
                      ':-DCODEC_H264=0} -DCODEC_AV1=1\n', mk)
        self.assertEqual(bsdmk.SWITCH_USED, {
            ('MKP_CODECS', '-DCODEC_H264=1'), ('MKP_CODECS', 'src/h264.c'),
            ('MKP_CODECS', 'src/hevc.c')})

    def test_no_switch(self):
        bsdmk.SWITCHES = {}
        mk = bsdmk.makefile(self.target(), 'test', '/nonexistent')
        self.assertNotIn('.if', mk)
        self.assertIn(' -DCODEC_H264=1 ', mk)
        self.assertEqual(bsdmk.SWITCH_USED, set())

    def test_make_reads_it(self):
        # BSD make gives the flag of each setting.
        make = next((m for m in (os.environ.get('BMAKE'), 'bmake', 'nbmake')
                     if m and shutil.which(m)), None)
        tooldir = os.environ.get('TOOLDIR')
        if not make and tooldir and os.path.exists(tooldir + '/bin/nbmake'):
            make = tooldir + '/bin/nbmake'
        if not make:
            self.skipTest('needs a BSD make')
        import subprocess
        tmp = tempfile.mkdtemp()
        try:
            mf = os.path.join(tmp, 'Makefile')
            with open(mf, 'w') as f:
                f.write('F=\t%s\nall:\n\t@echo ${F}\n'
                        % bsdmk._word('-DCODEC_H264=1'))
            for setting, want in (([], '1'), (['MKP_CODECS=yes'], '1'),
                                  (['MKP_CODECS=no'], '0')):
                r = subprocess.run([make, '-f', mf] + setting, cwd=tmp,
                                   capture_output=True, text=True,
                                   check=True)
                self.assertEqual(r.stdout.strip(), '-DCODEC_H264=' + want)
        finally:
            shutil.rmtree(tmp)


if __name__ == '__main__':
    unittest.main()
