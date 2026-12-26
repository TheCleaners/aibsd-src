#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case copy
copy_head() {
	atf_set "descr" "Tests copies in the kernel, reads and writes with" \
		"flags, and locks of open files for Linux programs"
}

copy_body() {
	h_ensure_emul_exists
	atf_check -s exit:0 "$(atf_get_srcdir)/h_copy"
}

atf_init_test_cases() {
	atf_add_test_case copy
}
