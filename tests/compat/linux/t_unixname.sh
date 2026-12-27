#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case unixname
unixname_head() {
	atf_set "descr" "Tests names of local sockets that are not files"
}

unixname_body() {
	h_ensure_emul_exists
	atf_check -s exit:0 "$(atf_get_srcdir)/h_unixname"
}

atf_init_test_cases() {
	atf_add_test_case unixname
}
