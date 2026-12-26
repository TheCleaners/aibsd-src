#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case termios
termios_head() {
	atf_set "descr" "Tests the terminal of Linux programs: speeds," \
		"modes and the controlling terminal"
}

termios_body() {
	h_ensure_emul_exists
	[ -c /dev/ptmx -a -d /dev/pts ] || atf_skip "no /dev/ptmx"
	atf_check -s exit:0 "$(atf_get_srcdir)/h_termios"
}

atf_init_test_cases() {
	atf_add_test_case termios
}
