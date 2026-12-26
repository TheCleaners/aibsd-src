#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case options
options_head() {
	atf_set "descr" "Tests options and control messages of sockets" \
		"for Linux programs"
}

options_body() {
	h_ensure_emul_exists
	atf_check -s exit:0 "$(atf_get_srcdir)/h_sockopt"
}

atf_init_test_cases() {
	atf_add_test_case options
}
