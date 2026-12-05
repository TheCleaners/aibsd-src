#!/usr/bin/env python3
"""mkdata.py -- what postinstall(8) needs to update an old /etc/drirc.

    mkdata.py XSRC OUTDIR

Run at import time (a Mesa import or update), never by build.sh; its
outputs are kept in this directory and installed under
/usr/X11R7/share/mesa/drirc-upgrade.

Before Mesa 26, NetBSD installed Mesa's whole defaults file as
/etc/drirc.  Mesa 26 reads its defaults from /usr/X11R7/share/drirc.d
and /etc/drirc after them, as the administrator's overrides, so an old
/etc/drirc reapplies old defaults over the new ones.  postinstall's
drirc item keeps what the administrator changed and drops the rest; it
compares the file with:

shipped-defaults.conf
    every entry of every defaults file NetBSD installed as /etc/drirc
    (from NetBSD's xsrc history of MesaLib and MesaLib.old), in drirc
    form.
gone
    "driver NAME": a driver an old file names that Mesa 26 does not
    have; "option NAME": an option the old Mesa defined or set whose
    name appears nowhere in Mesa 26's imported sources; "rename OLD
    NEW": a Vulkan driver's option that Mesa 26 has as a common one
    (radv_zero_vram is vk_zero_vram).  What this cannot
    decide is not listed, so postinstall keeps it.
"""

import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

# Where each version kept the file NetBSD installed as /etc/drirc.
OLD = ['external/mit/MesaLib/dist/src/util/00-mesa-defaults.conf',
       'external/mit/MesaLib/dist/src/util/drirc',
       'external/mit/MesaLib/dist/src/mesa/drivers/dri/common/drirc',
       'external/mit/MesaLib.old/dist/src/util/00-mesa-defaults.conf',
       'external/mit/MesaLib.old/dist/src/util/drirc',
       'external/mit/MesaLib.old/dist/src/mesa/drivers/dri/common/drirc']
OLDTREES = ['external/mit/MesaLib/dist', 'external/mit/MesaLib.old/dist']
NEW = 'external/mit/mesa/dist'

OPTDEF = re.compile(r'DRI_CONF_OPT_[A-Z0-9_]+\(\s*([a-z][a-z0-9_]*)')
# Driver prefixes an option may have lost for the common Vulkan one.
PREFIXES = ('radv_', 'anv_')
# NetBSD's own history only: what releases shipped.
REF = 'upstream/trunk'


def new_options(top):
    """Option names Mesa 26 declares or sets."""
    out = set()
    for f in files(os.path.join(top, 'src'), ('.h', '.c', '.conf', '.py')):
        text = open(f, errors='replace').read()
        if f.endswith('.conf'):
            out |= set(re.findall(r'<option\s+name="([a-z0-9_]+)"', text))
        elif f.endswith('.py'):
            out |= set(re.findall(r'["\']((?:vk|radv|anv)_[a-z0-9_]+)["\']',
                                  text))
        else:
            out |= set(OPTDEF.findall(text))
    return out


def renamed(old, new):
    """old's name in new as the common vk_ option, or None: only a
    Vulkan driver's option that became common, never one driver's
    option onto another's."""
    for p in PREFIXES:
        if old.startswith(p) and 'vk_' + old[len(p):] in new:
            return 'vk_' + old[len(p):]
    return None


def git(xsrc, *args):
    return subprocess.run(['git', '-C', xsrc] + list(args), check=True,
                          capture_output=True).stdout


def shipped(xsrc):
    """[(date, text)] of every distinct old defaults file, oldest first."""
    blobs = {}
    for p in OLD:
        log = git(xsrc, 'log', REF, '--format=%H %ad', '--date=short',
                  '--', p).decode().split('\n')
        for line in filter(None, log):
            c, d = line.split()
            try:
                b = git(xsrc, 'rev-parse', '-q', '--verify',
                        '%s:%s' % (c, p)).decode().strip()
            except subprocess.CalledProcessError:
                continue            # deleted there
            if b not in blobs or d < blobs[b][0]:
                blobs[b] = (d, b)
    out = []
    for d, b in sorted(blobs.values()):
        out.append((d, git(xsrc, 'cat-file', 'blob', b).decode()))
    return out


def key(elem):
    return (elem.tag,) + tuple(sorted(elem.attrib.items()))


def union(texts):
    """One drirc tree with every (device, section, option) of texts, the
    first value seen for each value-distinct entry kept (later values
    of the same option are kept too, as further entries)."""
    root = ET.Element('driconf')
    devs, secs, seen = {}, {}, set()
    for _, text in texts:
        for dev in ET.fromstring(text.encode()).iter('device'):
            dk = key(dev)
            if dk not in devs:
                devs[dk] = ET.SubElement(root, 'device', dict(dev.attrib))
            for sec in dev:
                if sec.tag not in ('application', 'engine'):
                    continue
                sk = (dk, key(sec))
                if sk not in secs:
                    secs[sk] = ET.SubElement(devs[dk], sec.tag,
                                             dict(sec.attrib))
                for opt in sec.iter('option'):
                    ok = (sk, opt.get('name', ''), opt.get('value', ''))
                    if ok not in seen:
                        seen.add(ok)
                        ET.SubElement(secs[sk], 'option', dict(opt.attrib))
    return root


def names(root, tag, attr):
    return {v for e in root.iter(tag) if (v := e.get(attr))}


def files(top, exts):
    for d, _, fs in os.walk(top):
        for f in fs:
            p = os.path.join(d, f)
            if f.endswith(exts) and os.path.isfile(p):
                yield p


def new_drivers(top):
    """The driver names Mesa 26 answers to in a drirc device."""
    out = set()
    for f in files(os.path.join(top, 'src'), ('.conf',)):
        try:
            out |= names(ET.parse(f).getroot(), 'device', 'driver')
        except ET.ParseError:
            pass
    dril = open(os.path.join(top, 'src/gallium/targets/dril/meson.build')
                ).read()
    for lst in re.findall(r'\[\s*with_[a-z0-9_ ]+,\s*\[([^\]]*)\]', dril):
        out |= set(re.findall(r"'([a-z0-9_]+)'", lst))
    return out


def main(argv):
    if len(argv) != 2:
        print((__doc__ or '').split('\n\n')[1], file=sys.stderr)
        return 2
    xsrc, outdir = argv
    texts = shipped(xsrc)
    old = union(texts)

    # Old option names: set by an old file, or defined by an old tree.
    oldopts = names(old, 'option', 'name')
    for t in OLDTREES:
        for f in files(os.path.join(xsrc, t, 'src'), ('.h', '.c')):
            oldopts |= set(OPTDEF.findall(open(f, errors='replace').read()))
    # Present in Mesa 26: the name anywhere in its sources, as a word.
    words = set()
    for f in files(os.path.join(xsrc, NEW), ('.h', '.c', '.cpp', '.py',
                                              '.conf', '.build', '.xml')):
        words |= set(re.findall(r'[A-Za-z_][A-Za-z0-9_]*',
                                open(f, errors='replace').read()))
    newopts = new_options(os.path.join(xsrc, NEW))
    goneopts, renames = [], []
    for o in sorted(o for o in oldopts if o not in words):
        n = renamed(o, newopts)
        if n:
            renames.append((o, n))
        else:
            goneopts.append(o)
    gonedrv = sorted(names(old, 'device', 'driver') -
                     new_drivers(os.path.join(xsrc, NEW)))

    head = ('<?xml version="1.0" standalone="yes"?>\n'
            '<!-- Generated by mkdata.py; do not edit.  Every entry of the\n'
            '     defaults NetBSD installed as /etc/drirc (Mesa %s). -->\n'
            % ', '.join('of %s' % d for d, _ in texts))
    ET.indent(old, '    ')
    with open(os.path.join(outdir, 'shipped-defaults.conf'), 'w') as f:
        f.write(head + ET.tostring(old, encoding='unicode') + '\n')
    with open(os.path.join(outdir, 'gone'), 'w') as f:
        f.write('# Generated by mkdata.py; do not edit.  What Mesa 26 no '
                'longer has.\n')
        for d in gonedrv:
            f.write('driver %s\n' % d)
        for o in goneopts:
            f.write('option %s\n' % o)
        for o, n in renames:
            f.write('rename %s %s\n' % (o, n))
    print('%d shipped files, %d entries; gone: %d drivers, %d options; '
          '%d renamed' % (len(texts), len(list(old.iter('option'))),
                          len(gonedrv), len(goneopts), len(renames)))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
