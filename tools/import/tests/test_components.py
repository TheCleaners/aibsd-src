"""Tests for components and presets (nbimport/components.py), and for
the closure <bsd.own.mk> computes from bsd.components.mk when a BSD
make is at hand.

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

from nbimport import components                       # noqa: E402

TOP = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))

PRESETS = '''
[minimal]
description = "small"
[desktop]
description = "graphics"
'''

COMPS = '''
[MKCORE]
description = "the core"
presets = ["desktop"]
modules = ["core"]

[MKDRV]
description = "a driver"
needs = ["MKCORE"]
presets = ["desktop"]
modules = ["drv"]
follow = ["MKDRVFIRMWARE"]

[MKTOOL]
description = "a tool on the driver"
needs = ["MKDRV"]
default = false
'''

# A component whose default follows an MK variable.
COMPS_GFX = COMPS + '''
[MKGFX]
description = "on with X11"
presets = ["desktop"]
default = "MKX11"
'''


def write(root, path, text):
    p = os.path.join(root, path)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w') as f:
        f.write(text)


class Tree:
    """A small tree: presets, one project, set lists."""

    def __init__(self, comps=COMPS, lists=None):
        self.root = tempfile.mkdtemp()
        write(self.root, components.PRESETS, PRESETS)
        write(self.root, 'p/import.conf', 'name = "p"\n')
        write(self.root, 'p/components.toml', comps)
        for arch, conf in components.KERNELS:
            write(self.root, conf, 'drv*\tat pci?\n' if arch == 'i386'
                  else '#drv*\tat pci?\n')
        for d in components.SETLISTS:
            os.makedirs(os.path.join(self.root, d))
        write(self.root, 'distrib/sets/lists/modules/mi', lists or (
            './@MODULEDIR@/core\t\tmodules-base-kernel\tkmod,core\n'
            './@MODULEDIR@/core/core.kmod\tmodules-base-kernel\tkmod,core\n'
            './@MODULEDIR@/drv/drv.kmod\tmodules-base-kernel\tkmod,drv\n'
            './@MODULEDIR@/other/other.kmod\tmodules-base-kernel\tkmod\n'
            './@MODULEDIR@/old/old.kmod\tbase-obsolete\tobsolete\n'))

    def load(self):
        return components.load(self.root, ['p/components.toml'])

    def close(self):
        shutil.rmtree(self.root)


class ComponentsTest(unittest.TestCase):

    def tree(self, *a, **kw):
        t = Tree(*a, **kw)
        self.addCleanup(t.close)
        return t

    def test_closure(self):
        comps, presets = self.tree().load()
        self.assertEqual(comps['MKTOOL'].allneeds, ['MKCORE', 'MKDRV'])
        self.assertEqual(comps['MKCORE'].neededby, ['MKDRV', 'MKTOOL'])
        self.assertEqual(comps['MKDRV'].keyword, 'drv')
        self.assertEqual(sorted(presets), ['desktop', 'minimal'])

    def test_makefile(self):
        mk = components.makefile(*self.tree().load())
        self.assertIn('_COMPONENTS=\tMKCORE MKDRV MKTOOL\n', mk)
        self.assertIn('_PRESET.desktop=\tMKCORE MKDRV\n', mk)
        self.assertIn('_PRESET.minimal=\t\n', mk)
        self.assertIn('_COMPONENT_NEEDS.MKTOOL=\tMKCORE MKDRV\n', mk)
        self.assertIn('_COMPONENT_NEEDEDBY.MKCORE=\tMKDRV MKTOOL\n', mk)
        self.assertIn('_COMPONENT_FOLLOW.MKDRV=\tMKDRVFIRMWARE\n', mk)
        self.assertIn('_COMPONENT_DEFAULT.MKTOOL=\tno\n', mk)
        self.assertIn('_COMPONENT_INKERNEL.MKDRV=\ti386\n', mk)

    def test_setlists(self):
        t = self.tree()
        comps, _ = t.load()
        self.assertEqual(components.check_setlists(t.root, comps), [])
        t2 = self.tree(lists='./@MODULEDIR@/drv/drv.kmod\tx\tkmod\n'
                       './@MODULEDIR@/other/o.kmod\tx\tkmod,core\n')
        p = components.check_setlists(t2.root, t2.load()[0])
        self.assertEqual(len(p), 2)
        self.assertIn('drv lacks keyword drv', p[0])
        self.assertIn('other carries core', p[1])

    def refused(self, comps, text):
        with self.assertRaises(components.ComponentError) as e:
            self.tree(comps).load()
        self.assertIn(text, str(e.exception))

    def test_refusals(self):
        self.refused('[MKA]\ndescription = "a"\ndefault = "MKB"\n'
                     '[MKB]\ndescription = "b"\n', 'default follows MKB')
        self.refused('[MKA]\ndescription = "a"\ndefault = "x11"\n',
                     'neither true, false nor an MK variable')
        self.refused('[MKA]\ndescription = "a"\nneeds = ["MKB"]\n',
                     'which is no component')
        self.refused('[MKA]\ndescription = "a"\nneeds = ["MKB"]\n'
                     '[MKB]\ndescription = "b"\nneeds = ["MKA"]\n',
                     'need each other')
        self.refused('[MKA]\ndescription = "a"\npresets = ["server"]\n',
                     'no preset server')
        self.refused('[MKA]\ndescription = "a"\npresets = ["desktop"]\n'
                     'needs = ["MKB"]\n[MKB]\ndescription = "b"\n',
                     'which it needs, is not')
        self.refused('[A]\ndescription = "a"\n', 'is an MK variable')
        self.refused('[MKA]\ndescription = "a"\nflavour = 1\n',
                     'unknown fields flavour')


def bmake():
    """A BSD make: $BMAKE, bmake or nbmake on the path, or the nbmake of
    the tools directory $TOOLDIR."""
    for m in (os.environ.get('BMAKE'), 'bmake', 'nbmake',
              os.path.join(os.environ.get('TOOLDIR', '/nonexistent'),
                           'bin', 'nbmake')):
        if m and shutil.which(m):
            return m
    return None


class MakeTree(unittest.TestCase):
    """<bsd.own.mk> of the tree settling COMPS (bsd.components.mk
    found first on the path); the tests are in the subclasses."""

    COMPS = COMPS

    @classmethod
    def setUpClass(cls):
        if not bmake():
            raise RuntimeError('the closure tests need a BSD make: put '
                               'one on the path, or set BMAKE or TOOLDIR')
        cls.tree = Tree(comps=cls.COMPS)
        comps, presets = cls.tree.load()
        cls.mkdir = os.path.join(cls.tree.root, 'mk')
        write(cls.mkdir, 'bsd.components.mk',
              components.makefile(comps, presets))
        write(cls.mkdir, 'show.mk',
              '.include <bsd.own.mk>\nshow:\n'
              '.for v in ${_COMPONENTS} MKDRVFIRMWARE\n'
              '\t@echo ${v}=${${v}:U-}\n.endfor\n')

    @classmethod
    def tearDownClass(cls):
        cls.tree.close()

    def run_make(self, *args):
        r = subprocess.run(
            [bmake(), '-m', self.mkdir, '-m', os.path.join(TOP, 'share/mk'),
             '-f', os.path.join(self.mkdir, 'show.mk'),
             'MAKECONF=/dev/null', 'NETBSDSRCDIR=' + TOP, *args, 'show'],
            capture_output=True, text=True, cwd=self.mkdir)
        if r.returncode:
            return r.stderr
        return dict(line.split('=', 1) for line in r.stdout.split())


class ClosureTest(MakeTree):
    """The closure in the tree's <bsd.own.mk>, on this test's
    components."""

    def test_default(self):
        self.assertEqual(self.run_make(), {
            'MKCORE': 'yes', 'MKDRV': 'yes', 'MKTOOL': 'no',
            'MKDRVFIRMWARE': '-'})

    def test_preset(self):
        self.assertEqual(self.run_make('PRESET=minimal'), {
            'MKCORE': 'no', 'MKDRV': 'no', 'MKTOOL': 'no',
            'MKDRVFIRMWARE': 'no'})

    def test_explicit_on_pulls_needs(self):
        out = self.run_make('PRESET=minimal', 'MKTOOL=yes')
        self.assertEqual((out['MKCORE'], out['MKDRV'], out['MKTOOL']),
                         ('yes', 'yes', 'yes'))

    def test_explicit_off_takes_dependents(self):
        out = self.run_make('MKCORE=no')
        self.assertEqual((out['MKDRV'], out['MKDRVFIRMWARE']), ('no', 'no'))

    def test_follow_kept_for_kernel(self):
        out = self.run_make('MKDRV=no', 'MACHINE_ARCH=i386')
        self.assertEqual(out['MKDRVFIRMWARE'], '-')
        out = self.run_make('MKDRV=no', 'MACHINE_ARCH=x86_64')
        self.assertEqual(out['MKDRVFIRMWARE'], 'no')

    def test_follow_explicit_stays(self):
        out = self.run_make('MKDRV=no', 'MKDRVFIRMWARE=yes')
        self.assertEqual(out['MKDRVFIRMWARE'], 'yes')

    def test_conflict(self):
        err = self.run_make('MKCORE=no', 'MKDRV=yes')
        self.assertIn('MKDRV=yes needs MKCORE, which is set to no', err)

    def test_empty_preset(self):
        self.assertEqual(self.run_make('PRESET='), self.run_make())

    def test_unknown_preset(self):
        self.assertIn('no preset bogus', self.run_make('PRESET=bogus'))



class DefaultVariableTest(MakeTree):
    """A component's default that follows an MK variable."""

    COMPS = COMPS_GFX

    def test_default(self):
        self.assertEqual(self.run_make()['MKGFX'], 'no')

    def test_preset(self):
        self.assertEqual(self.run_make('PRESET=minimal')['MKGFX'], 'no')
        self.assertEqual(self.run_make('PRESET=desktop')['MKGFX'], 'yes')

    def test_follows_variable(self):
        self.assertEqual(self.run_make('MKX11=yes')['MKGFX'], 'yes')
        self.assertEqual(self.run_make('MKX11=no')['MKGFX'], 'no')
        self.assertEqual(self.run_make('MKX11=yes', 'MKGFX=no')['MKGFX'],
                         'no')


if __name__ == '__main__':
    unittest.main()
