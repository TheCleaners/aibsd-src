#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case unknown
unknown_head() {
	atf_set "descr" "Tests that an ioctl(2) that nobody knows fails" \
		"for Linux programs"
}

unknown_body() {
	h_ensure_emul_exists
	atf_check -s exit:0 "$(atf_get_srcdir)/h_ioctl"
}

atf_init_test_cases() {
	atf_add_test_case unknown
}
