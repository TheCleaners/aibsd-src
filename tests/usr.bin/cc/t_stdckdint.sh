#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# <stdckdint.h>: C23 7.20.1p4 recommends a diagnostic when an operand or
# the result has plain char, bool or a bit-precise type; the header
# turns that into a compile error.  Allowed types must still compile.

mk_src() {
	# $1 = type, $2 = position (result, a, b)
	case $2 in
	result)	body='return ckd_add(&v, i, i);' ;;
	a)	body='return ckd_add(&r, v, i);' ;;
	b)	body='return ckd_mul(&r, i, v);' ;;
	esac
	cat > test.c <<EOF
#include <stdckdint.h>
int f(void) { $1 v = 1; int i = 1; int r = 0; (void)v; (void)r; $body }
EOF
}

reject() {
	for pos in result a b; do
		mk_src "$1" $pos
		atf_check -s not-exit:0 -o ignore -e match:"ckd_" \
		    cc -std=c23 -c test.c
	done
}

accept() {
	for pos in result a b; do
		mk_src "$1" $pos
		atf_check -s exit:0 -o empty -e empty \
		    cc -std=c23 -Wall -Werror -c test.c
	done
}

atf_test_case reject_char
reject_char_head() {
	atf_set "descr" "ckd_* reject plain char operands and results"
	atf_set "require.progs" "cc"
}
reject_char_body() {
	reject char
}

atf_test_case reject_bool
reject_bool_head() {
	atf_set "descr" "ckd_* reject bool operands and results"
	atf_set "require.progs" "cc"
}
reject_bool_body() {
	reject bool
}

atf_test_case reject_bitint
reject_bitint_head() {
	atf_set "descr" "ckd_* reject bit-precise operands and results"
	atf_set "require.progs" "cc"
}
reject_bitint_body() {
	reject '_BitInt(37)'
}

atf_test_case accept_integers
accept_integers_head() {
	atf_set "descr" "ckd_* accept the standard integer types"
	atf_set "require.progs" "cc"
}
accept_integers_body() {
	for t in 'signed char' 'unsigned char' short 'unsigned short' \
	    int unsigned long 'unsigned long' 'long long' \
	    'unsigned long long'; do
		accept "$t"
	done
}

atf_init_test_cases() {
	atf_add_test_case reject_char
	atf_add_test_case reject_bool
	atf_add_test_case reject_bitint
	atf_add_test_case accept_integers
}
