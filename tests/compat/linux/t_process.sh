#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case process
process_head() {
	atf_set "descr" "Tests what Linux programs ask and set about" \
		"themselves"
}

process_body() {
	h_ensure_emul_exists
	atf_check -s exit:0 "$(atf_get_srcdir)/h_process"
}

atf_test_case signals
signals_head() {
	atf_set "descr" "Linux programs send, see and take signals by" \
	    "their Linux numbers"
}

signals_body() {
	h_ensure_emul_exists
	atf_check -s exit:0 "$(atf_get_srcdir)/h_sigrange"
}

atf_test_case missing_signals
missing_signals_head() {
	atf_set "descr" "Linux programs get every one of Linux's signals"
}

missing_signals_body() {
	h_ensure_emul_exists
	atf_expect_fail "the kernel has no signals for Linux's 16, 63 and 64"
	atf_check -s exit:0 "$(atf_get_srcdir)/h_sigmissing"
}

atf_init_test_cases() {
	atf_add_test_case signals
	atf_add_test_case missing_signals
	atf_add_test_case process
}
