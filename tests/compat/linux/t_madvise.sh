#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case madvise
madvise_head() {
	atf_set "descr" "Tests that madvise(2) does to memory what Linux" \
		"programs expect of it"
}

madvise_body() {
	h_ensure_emul_exists
	atf_check -s exit:0 "$(atf_get_srcdir)/h_madvise"
}

atf_init_test_cases() {
	atf_add_test_case madvise
}
