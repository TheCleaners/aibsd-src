#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case mmap
mmap_head() {
	atf_set "descr" "Tests where mmap(2) puts memory that Linux" \
		"programs want at an address or below 2 GB"
}

mmap_body() {
	h_ensure_emul_exists
	atf_check -s exit:0 "$(atf_get_srcdir)/h_mmap"
}

atf_init_test_cases() {
	atf_add_test_case mmap
}
