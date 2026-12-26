#	$NetBSD$
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Copyright (c) 2026 The aiBSD contributors
# All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.
#

# What compiled code calls of the compiler's own support library, and
# what of it each program and shared library needs a copy of its own of:
# the model of the CPU that __builtin_cpu_supports and target_clones read.
# With cc, and with clang where cc is another compiler.

compilers() {
	local c found=

	for c in cc clang /usr/lib/llvm-*/bin/clang; do
		command -v "$c" >/dev/null 2>&1 || continue
		if "$c" --version 2>/dev/null | grep -q clang; then
			case $found in
			*clang*)	continue ;;
			esac
			found="$found $c:clang"
		elif [ "$c" = cc ]; then
			found="$found $c:gcc"
		fi
	done
	echo $found
}

# build_run language expected-output options...: compiles t.c with each
# compiler and runs it.  $CLANG_ONLY: with clang alone.
build_run() {
	local lang="$1" want="$2" c cc tried=
	shift 2

	for c in $(compilers); do
		cc=${c%:*}
		[ -z "$CLANG_ONLY" ] || [ "${c##*:}" = clang ] || continue
		tried=yes
		echo "$cc $*"
		rm -f t
		atf_check -s exit:0 -o ignore -e ignore "$cc" -O1 -o t "$@" \
		    -x "$lang" t.c
		atf_check -s exit:0 -o inline:"$want\n" env LD_LIBRARY_PATH=. ./t
	done
	[ -n "$tried" ] || atf_skip "clang is not installed"
}

# A feature the CPU is known to have is there, so that a model nobody
# filled in is noticed.
cpu_source() {
	cat > t.c << 'EOF'
#include <stdio.h>
#if defined(__aarch64__)
#define	BASE	"fp"
#define	CLONES	"sve2", "lse", "default"
#else
#define	BASE	"sse2"
#define	CLONES	"avx2", "sse4.2", "default"
#endif

__attribute__((__target_clones__(CLONES)))
int
sum(const int *a, int n)
{
	int s = 0;

	for (int i = 0; i < n; i++)
		s += a[i];
	return s;
}

int
has_base(void)
{
#ifndef __aarch64__
	__builtin_cpu_init();
#endif
	return __builtin_cpu_supports(BASE) != 0;
}

#ifndef LIBRARY
int
main(void)
{
	int a[100];

	for (int i = 0; i < 100; i++)
		a[i] = i;
	printf("%d %d\n", sum(a, 100), has_base());
	return 0;
}
#endif
EOF
	# GCC has no __builtin_cpu_supports for aarch64.
	case $(uname -p) in
	aarch64*)	CLANG_ONLY=yes ;;
	i386)		CLANG_ONLY=
			[ "$(sysctl -n machdep.sse2)" = 1 ] ||
			    atf_skip "the CPU has no SSE2"
			;;
	*)		CLANG_ONLY= ;;
	esac
}

cpu_head() {
	atf_set "descr" "$1"
	atf_set "require.progs" "cc"
	atf_set "require.arch" "x86_64 i386 aarch64"
}

atf_test_case cpu_dynamic
cpu_dynamic_head() {
	cpu_head "CPU features and target_clones, dynamic programs"
}
cpu_dynamic_body() {
	cpu_source
	build_run c "4950 1"
	build_run c "4950 1" -fPIE -pie
}

atf_test_case cpu_static
cpu_static_head() {
	cpu_head "CPU features and target_clones, static programs"
}
cpu_static_body() {
	cpu_source
	build_run c "4950 1" -static
}

atf_test_case cpu_cxx
cpu_cxx_head() {
	cpu_head "CPU features and target_clones, C++"
}
cpu_cxx_body() {
	cpu_source
	build_run c++ "4950 1"
}

atf_test_case cpu_rtlib
cpu_rtlib_head() {
	cpu_head "target_clones with clang's --rtlib=compiler-rt"
}
cpu_rtlib_body() {
	cpu_source
	CLANG_ONLY=yes
	build_run c "4950 1" --rtlib=compiler-rt
	build_run c "4950 1" --rtlib=compiler-rt -static
}

atf_test_case cpu_m32
cpu_m32_head() {
	atf_set "descr" "CPU features and target_clones, 32-bit programs"
	atf_set "require.progs" "cc"
	atf_set "require.arch" "x86_64"
}
cpu_m32_body() {
	[ -e /usr/lib/i386/libc.so ] || atf_skip "no 32-bit libraries"
	cpu_source
	build_run c "4950 1" -m32
	build_run c "4950 1" -m32 -static
}

atf_test_case cpu_shared
cpu_shared_head() {
	cpu_head "CPU features and target_clones in a shared library"
}
cpu_shared_body() {
	local c cc

	cpu_source
	cat > main.c << 'EOF'
#include <stdio.h>
int sum(const int *, int);
int has_base(void);
int
main(void)
{
	int a[] = { 1, 2, 3 };

	printf("%d %d\n", sum(a, 3), has_base());
	return 0;
}
EOF
	for c in $(compilers); do
		cc=${c%:*}
		[ -z "$CLANG_ONLY" ] || [ "${c##*:}" = clang ] || continue
		atf_check -s exit:0 -o ignore -e ignore "$cc" -O1 -fPIC \
		    -shared -DLIBRARY -Wl,-z,defs -Wl,-z,text -o libt.so t.c
		# The library's own, which no other object may bind to.
		atf_check -s exit:1 -o empty -e ignore \
		    sh -c "nm -D libt.so | grep -E '__cpu_model|__aarch64_cpu'"
		atf_check -s exit:0 -o ignore -e ignore "$cc" -o t main.c \
		    -L. -lt
		atf_check -s exit:0 -o inline:"6 1\n" \
		    env LD_LIBRARY_PATH=. ./t
	done
}

atf_test_case arithmetic
arithmetic_head() {
	atf_set "descr" "half precision and complex arithmetic"
	atf_set "require.progs" "cc"
	atf_set "require.arch" "x86_64 i386 aarch64"
}
arithmetic_body() {
	local sse=

	cat > t.c << 'EOF'
#include <stdio.h>

volatile _Float16 h = 1.5f16;
volatile float f = 2.0f;
volatile double d = 0.25;
volatile long double l = 3.0L;
volatile _Complex float cf = 1.0f + 2.0fi;
volatile _Complex long double cl = 3.0L + 4.0Li;

int
main(void)
{
	/* Conversions both ways, through each wider type. */
	h = (_Float16)(h * f);			/* 3 */
	d = d + h;				/* 3.25 */
	h = (_Float16)d;
	l = l * h;				/* 9.75 */
	h = (_Float16)l;
	printf("%.2f\n", (double)h);

	cf = cf * cf;				/* -3 + 4i */
	cl = cl * cl;				/* -7 + 24i */
	printf("%.0f %.0f %.0Lf %.0Lf\n", (double)__real__ cf,
	    (double)__imag__ cf, __real__ cl, __imag__ cl);

	return 0;
}
EOF
	CLANG_ONLY=
	case $(uname -p) in
	i386)	[ "$(sysctl -n machdep.sse2)" = 1 ] ||
		    atf_skip "the CPU has no SSE2"
		sse=-msse2
		;;
	esac
	build_run c "9.75\n-3 4 -7 24" $sse
	build_run c "9.75\n-3 4 -7 24" $sse -static
	if [ "$(uname -p)" = x86_64 ] && [ -e /usr/lib/i386/libc.so ]; then
		build_run c "9.75\n-3 4 -7 24" -m32 -msse2
	fi
}

atf_test_case int128
int128_head() {
	atf_set "descr" "__int128 division and conversions"
	atf_set "require.progs" "cc"
	atf_set "require.arch" "x86_64 aarch64"
}
int128_body() {
	cat > t.c << 'EOF'
#include <stdio.h>

volatile __int128 q = (__int128)1 << 100;
volatile float f;
volatile double d;
volatile long double l;

int
main(void)
{
	f = (float)q;
	d = (double)q;
	l = (long double)q;
	printf("%d %d %d %d\n", (__int128)f == q, (__int128)d == q,
	    (__int128)l == q, q / 3 * 3 + q % 3 == q);
	return 0;
}
EOF
	CLANG_ONLY=
	build_run c "1 1 1 1"
	build_run c "1 1 1 1" -static
}

atf_init_test_cases() {
	atf_add_test_case cpu_dynamic
	atf_add_test_case cpu_static
	atf_add_test_case cpu_cxx
	atf_add_test_case cpu_rtlib
	atf_add_test_case cpu_m32
	atf_add_test_case cpu_shared
	atf_add_test_case arithmetic
	atf_add_test_case int128
}
