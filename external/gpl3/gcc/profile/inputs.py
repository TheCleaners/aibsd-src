#!/usr/bin/env python3
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
"""Preprocess the files that the compiler is trained with.

usage: inputs.py KERNEL-LOG KERNEL-OBJDIR GCC-LOG BACKEND-OBJDIR OUTDIR

The logs are those of a kernel build and of a build of the native compiler;
the files are compiled as the log says, but with -E.
"""
import concurrent.futures as cf
import os
import re
import shlex
import subprocess
import sys

KERNEL = '''kern_exec kern_event vfs_bio uipc_socket kern_sig subr_pool
vfs_syscalls kern_runq kern_proc uvm_map uvm_amap uvm_fault tcp_input
tcp_output ip_input if route bpf ffs_alloc vfs_cache if_wm nvme xhci audio
rf_netbsdkintf pmap subr_prf tty wsdisplay'''.split()
GCC = '''tree-ssa-pre fold-const ipa-inline tree-vect-stmts lra-constraints
haifa-sched combine expr gimplify dwarf2out df-scan cfgexpand'''.split()
DROP = ('-c', '-MD', '-MMD', '-MP')
DROPARG = ('-o', '-MF', '-MT', '-MQ')


def commands(log, names, ext, cwd, out, oext):
    found = {}
    for line in open(log, errors='replace'):
        m = re.search(r'\S*--netbsd\S*-(gcc|c\+\+|g\+\+) .*', line)
        if not m or ' -c ' not in line or ext not in line:
            continue
        try:
            args = shlex.split(m[0])
        except ValueError:
            continue
        src = [a for a in args if a.endswith(ext)]
        name = os.path.basename(src[-1])[:-len(ext)] if src else ''
        if name not in names or name in found:
            continue
        cmd, skip = [], False
        for a in args:
            if skip:
                skip = False
            elif a in DROPARG:
                skip = True
            elif a not in DROP and not a.startswith('-fprofile'):
                cmd.append(a)
        found[name] = (cmd + ['-E', '-w', '-o', f'{out}/{name}{oext}'], cwd)
    missing = [n for n in names if n not in found]
    if missing:
        print(log, 'does not compile', *missing, file=sys.stderr)
    return list(found.values())


def run(job):
    r = subprocess.run(job[0], cwd=job[1], capture_output=True, text=True)
    if r.returncode != 0:
        print(job[0][-1], r.stderr[:300], file=sys.stderr)
    return r.returncode == 0


def main():
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    klog, kobj, glog, gobj, out = map(os.path.abspath, sys.argv[1:])
    for d in ('c', 'cc'):
        os.makedirs(f'{out}/{d}', exist_ok=True)
    jobs = commands(klog, KERNEL, '.c', kobj, out + '/c', '.i') + \
        commands(glog, GCC, '.cc', gobj, out + '/cc', '.ii')
    with cf.ThreadPoolExecutor(4) as pool:
        good = sum(pool.map(run, jobs))
    print(good, 'files of', len(KERNEL) + len(GCC))
    sys.exit(good != len(KERNEL) + len(GCC))


main()
