#!/bin/sh
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#
# pack.sh OUT ARCH: make ARCH.tar.xz here of the counters that train.sh left
# in OUT.  Needs GNU tar.

[ $# = 2 ] || { sed -n '5,6s/^# //p' "$0" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd) || exit 1
t=$(mktemp -d "${TMPDIR:-/tmp}/pack.XXXXXX") || exit 1
trap 'rm -rf "$t"' EXIT
for d in backend cc1 cc1plus common common-target libbacktrace libcody \
    libcpp libdecnumber libiberty; do
	o=$(find "$1" -type d \( -path "*/gcc/usr.bin/$d" -o \
	    -path "*/gcc/lib/$d" \))
	[ -d "$o" ] || { echo "no counters for $d" >&2; exit 1; }
	mkdir "$t/$d" && cp "$o"/*.gcda "$t/$d/" || exit 1
done
(cd "$t" && tar --format=ustar --sort=name --mtime=@0 --owner=0 --group=0 \
    --numeric-owner --mode=u=rw,go=r,a+X -cf - -- *) |
    xz -9e > "$here/$2.tar.xz"
ls -l "$here/$2.tar.xz"
