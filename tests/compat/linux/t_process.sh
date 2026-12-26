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

atf_init_test_cases() {
	atf_add_test_case process
}
