#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case procfs cleanup
procfs_head() {
	atf_set "descr" "Tests what Linux programs find in /proc about" \
		"themselves"
	atf_set "require.user" "root"
}

procfs_body() {
	h_ensure_emul_exists
	mkdir proc
	atf_check mount -t procfs -o linux procfs $(pwd)/proc
	atf_check -s exit:0 "$(atf_get_srcdir)/h_procfs"
}

procfs_cleanup() {
	umount $(pwd)/proc
}

atf_init_test_cases() {
	atf_add_test_case procfs
}
