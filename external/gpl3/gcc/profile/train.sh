#!/bin/sh
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#
# train.sh CC1 CC1PLUS INPUTS OUT: compile the training files on the target
# with compilers built with GCCPROFILE_RECORD=yes; the counters go to OUT.
# JOBS is the number of compilations at a time: up to 0.5 GB of memory each.

[ $# = 4 ] || { sed -n '5,6s/^# //p' "$0" >&2; exit 2; }
cc1=$1 cc1plus=$2 in=$3
PATH=$PATH:/sbin:/usr/sbin
mkdir -p "$4" || exit 1
GCOV_PREFIX=$4; export GCOV_PREFIX
t=$(mktemp -d "${TMPDIR:-/tmp}/train.XXXXXX") || exit 1
trap 'rm -rf "$t"' EXIT

# How kernels are compiled there, and an option for newer processors.
case $(uname -p) in
x86_64)	kern="-mno-red-zone -mcmodel=kernel" new=-march=x86-64-v3;;
aarch64) kern="-march=armv8-a+nofp+nosimd -mno-omit-leaf-frame-pointer"
	new=-march=armv8.2-a+sve;;
*)	kern= new=;;
esac

jobs() {
	local f b
	for f in "$in"/c/*.i; do
		b=$(basename "$f" .i)
		echo "$cc1 -std=gnu17 -O2 $kern" \
		    "-fno-strict-aliasing $f -o $t/$b.1.s"
		echo "$cc1 -std=gnu17 -O2 -g -fPIC $f -o $t/$b.2.s"
		case $b in
		[a-k]*)	echo "$cc1 -std=gnu17 -O3 $new $f -o $t/$b.3.s"
			echo "$cc1 -std=gnu17 -O0 $f -o $t/$b.4.s";;
		esac
	done
	for f in "$in"/cc/*.ii; do
		b=$(basename "$f" .ii)
		echo "$cc1plus -std=gnu++20 -O2 $f -o $t/$b.5.s"
	done
}

jobs > "$t/jobs"
: > "$t/fail"
export t
xargs -P "${JOBS:-$(sysctl -n hw.ncpuonline)}" -I '{}' sh -c \
    '{} -fpreprocessed -quiet -w 2>>"$t/err" && echo >> "$t/done" ||
	echo "{}" >> "$t/fail"' < "$t/jobs"
all=$(wc -l < "$t/jobs") good=$(cat "$t/done" 2>/dev/null | wc -l)
files=$(find "$4" -name '*.gcda' | wc -l)
echo $good of $all compilations, $files files with counters
[ $good -eq $all ] && [ $all -gt 0 ] && [ $files -gt 0 ] || {
	head -3 "$t/fail" "$t/err" >&2
	exit 1
}
