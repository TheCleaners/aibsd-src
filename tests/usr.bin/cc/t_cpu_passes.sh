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

# The compiler has passes that only one CPU needs.  Without them it still
# compiles everything, but the code is slow, or lacks what was asked for.

compile() {
	cat > t.c << 'EOF'
typedef float vec __attribute__((__vector_size__(32)));
void other(void);
void
store(vec *p, const vec *q)
{
	*p = *p * *q + *q;
	other();
}
void
add(int *__restrict a, const int *__restrict b, int n)
{
	for (int i = 0; i < n; i++)
		a[i] += b[i];
}
EOF
	atf_check -s exit:0 -o ignore -e ignore cc "$@" -S -o t.s t.c
}

atf_test_case avx_upper
avx_upper_head() {
	atf_set "descr" "AVX code cleans the upper register halves"
	atf_set "require.progs" "cc"
	atf_set "require.arch" "x86_64 i386"
}
avx_upper_body() {
	compile -O2 -mavx2
	atf_check -s exit:0 -o ignore grep ymm t.s
	atf_check -s exit:0 -o ignore grep vzeroupper t.s
}

atf_test_case branch_targets
branch_targets_head() {
	atf_set "descr" "functions begin with a branch target if asked to"
	atf_set "require.progs" "cc"
	atf_set "require.arch" "x86_64 i386 aarch64"
}
branch_targets_body() {
	case $(uname -p) in
	aarch64*)
		compile -O2 -mbranch-protection=bti
		atf_check -s exit:0 -o ignore grep -E 'hint[[:space:]]+34|bti[[:space:]]+c' t.s
		;;
	i386)
		compile -O2 -march=pentium4 -fcf-protection=branch
		atf_check -s exit:0 -o ignore grep endbr32 t.s
		;;
	*)
		compile -O2 -fcf-protection=branch
		atf_check -s exit:0 -o ignore grep endbr64 t.s
		;;
	esac
}

atf_test_case vector_length
vector_length_head() {
	atf_set "descr" "RISC-V vector code sets the vector length"
	atf_set "require.progs" "cc"
	atf_set "require.arch" "riscv64"
}
vector_length_body() {
	compile -O3 -march=rv64gcv
	atf_check -s exit:0 -o ignore grep -E 'vset(i?vli|vl)' t.s
}

atf_init_test_cases() {
	atf_add_test_case avx_upper
	atf_add_test_case branch_targets
	atf_add_test_case vector_length
}
