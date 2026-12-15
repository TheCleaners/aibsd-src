#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# C23 bit-precise integers (6.2.5): wide multiplication and division
# compile to calls into the compiler's runtime library (__mulbitint3,
# __divmodbitint4 for GCC) where the target has no native type that
# wide; programs using them must link, statically and dynamically, and
# compute the right values.

mk_src() {
	cat > test.c <<'EOF2'
#include <stdio.h>

#if !defined(__BITINT_MAXWIDTH__) || __BITINT_MAXWIDTH__ < 256
int main(void) { puts("no _BitInt(256)"); return 77; }
#else
typedef unsigned _BitInt(256) u256;
typedef _BitInt(128) s128;

static volatile unsigned long long seed = 0x9e3779b97f4a7c15ULL;

int
main(void)
{
	u256 a = (u256)seed << 40 | seed, b = (u256)seed * seed + 12345;	/* p < 2^233 */
	u256 p = a * b, q = p / b, r = p % b;
	s128 x = -(s128)seed * (s128)seed, y = (s128)seed + 7;
	s128 xq = x / y, xr = x % y;

	if (q != a || r != 0)
		return 1;
	if (xq * y + xr != x || xr > 0 || -xr >= y)
		return 2;
	puts("ok");
	return 0;
}
#endif
EOF2
}

run() {
	mk_src
	atf_check -s exit:0 -o empty -e empty cc -std=c23 $1 -o test test.c
	atf_check -s exit:0 -o inline:"ok\n" ./test
}

atf_test_case dynamic
dynamic_head() {
	atf_set "descr" "_BitInt(256) and _BitInt(128) mul/div link and run"
	atf_set "require.progs" "cc"
}
dynamic_body() {
	mk_src
	if ! cc -std=c23 -E -dM test.c | grep -q '__BITINT_MAXWIDTH__'; then
		atf_skip "the compiler has no _BitInt"
	fi
	run ""
}

atf_test_case static
static_head() {
	atf_set "descr" "the same, linked statically"
	atf_set "require.progs" "cc"
}
static_body() {
	mk_src
	if ! cc -std=c23 -E -dM test.c | grep -q '__BITINT_MAXWIDTH__'; then
		atf_skip "the compiler has no _BitInt"
	fi
	run -static
}

atf_init_test_cases() {
	atf_add_test_case dynamic
	atf_add_test_case static
}
