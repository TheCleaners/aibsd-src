#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# The program compares AT_EXECFN with its last argument.

atf_test_case path
path_head() {
	atf_set "descr" "Tests the auxiliary vector of a Linux program," \
		"with the path that was executed"
}

path_body() {
	h_ensure_emul_exists
	prog="$(atf_get_srcdir)/h_auxv"
	atf_check -s exit:0 "$prog" "$prog"

	atf_check cp "$prog" prog
	atf_check -s exit:0 ./prog ./prog
	atf_check -s exit:0 ./prog a b c ./prog

	# Not resolved, whatever it leads to.
	atf_check ln -s prog link
	atf_check -s exit:0 ./link ./link

	# As long as a relative path can get.
	atf_check mkdir -m 755 d
	long=.
	while [ ${#long} -lt 900 ]; do
		long=$long/d/..
	done
	atf_check -s exit:0 $long/prog $long/prog
}

atf_test_case script
script_head() {
	atf_set "descr" "Tests that a script's Linux interpreter gets the" \
		"path of the script"
}

script_body() {
	h_ensure_emul_exists
	atf_check cp "$(atf_get_srcdir)/h_auxv" prog
	echo "#!$(pwd)/prog" >script
	atf_check chmod 755 script
	atf_check -s exit:0 ./script
}

atf_init_test_cases() {
	atf_add_test_case path
	atf_add_test_case script
}
