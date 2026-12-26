#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case openat2 cleanup
openat2_head() {
	atf_set "descr" "Tests openat2(2): limits on where a path may" \
		"lead"
	atf_set "require.user" "root"
}

openat2_body() {
	h_ensure_emul_exists
	mkdir proc
	atf_check mount -t procfs -o linux procfs $(pwd)/proc
	atf_check -s exit:0 "$(atf_get_srcdir)/h_openat2"
}

openat2_cleanup() {
	umount $(pwd)/proc
}

atf_init_test_cases() {
	atf_add_test_case openat2
}
