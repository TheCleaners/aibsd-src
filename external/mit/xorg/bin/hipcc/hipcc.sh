#!/bin/sh
#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#
# hipcc: clang++ for HIP programs, with the options that upstream's hipcc
# adds.  clang finds HIP's headers, GPU libraries and runtime itself.

# Whether an option is followed by its argument.
takes_argument()
{
	case $1 in
	-o|-I|-L|-D|-U|-l|-include|-imacros|-isystem|-iquote|-idirafter|\
	-MF|-MT|-MQ|-Xclang|-Xlinker|-Xpreprocessor|-Xassembler|-Xarch_*|\
	-Xoffload-linker|-mllvm|-T|-u|-x|-z|-target)
		return 0 ;;
	esac
	return 1
}

clang=${HIP_CLANG_PATH:-/usr/bin}/clang++

arch=$HCC_AMDGPU_TARGET
sources= link=yes opt=-O3 lang= skip=
for a; do
	if [ -n "$skip" ]; then
		skip=
		continue
	fi
	takes_argument "$a" && skip=yes
	case $a in
	--offload-arch=*|--no-offload-arch=*|--amdgpu-target=*)
		arch=given ;;
	-c|-S|-E|-M|-MM|-fsyntax-only|--precompile)
		link= ;;
	-O*)	opt= ;;
	-x*)	lang=given ;;
	-*)	;;
	*.hip|*.cu|*.c++|*.cc|*.cp|*.cpp|*.cxx|*.C|*.CPP)
		sources=yes ;;
	esac
done
[ "$lang" ] && sources=yes

# For which GPUs: this machine's, unless told.
if [ -n "$sources" ] && [ "$arch" != given ]; then
	if [ -z "$arch" ]; then
		arch=$("${0%/*}/rocminfo" 2>/dev/null |
		    sed -n 's/^ *Name: *\(gfx[0-9a-f]*\) *$/\1/p' | sort -u |
		    tr '\n' ,)
		arch=${arch%,}
	fi
	if [ -z "$arch" ]; then
		echo "${0##*/}: no AMD GPU found here to compile for;" \
		    "say which with --offload-arch=gfx..." >&2
		exit 1
	fi
	arch=--offload-arch=$arch
else
	arch=
fi

# C++ sources are HIP too, unless a -x says what they are.
if [ -z "$lang" ]; then
	n=$# skip=
	while [ $n -gt 0 ]; do
		a=$1
		shift
		n=$((n - 1))
		if [ -n "$skip" ]; then
			skip=
			set -- "$@" "$a"
			continue
		fi
		takes_argument "$a" && skip=yes
		case $a in
		-*)	set -- "$@" "$a" ;;
		*.cu|*.c++|*.cc|*.cp|*.cpp|*.cxx|*.C|*.CPP)
			set -- "$@" -x hip "$a" -x none ;;
		*)	set -- "$@" "$a" ;;
		esac
	done
fi

# Objects alone are linked with HIP's runtime too.
exec "$clang" ${sources:+$opt} $arch ${link:+--hip-link} "$@"
