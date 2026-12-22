#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors.
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case aligned cleanup
aligned_head() {
	atf_set "descr" "malloc(9) memory suits any object; kmem(9) aligns n bytes to n up to that"
	atf_set "require.user" "root"
	atf_set "timeout" "120"
}
aligned_body() {
	if ! modload $(atf_get_srcdir)/malloc_align_tester/malloc_align_tester.kmod; then
		# Refused where the securelevel forbids it; else a defect.
		if [ "$(sysctl -n kern.securelevel)" -gt 0 ]; then
			atf_skip "cannot load malloc_align_tester.kmod"
		fi
		atf_fail "$(dmesg | grep malloc_align_tester | tail -1)"
	fi
}
aligned_cleanup() {
	# Not loaded when the body skipped; a cleanup must succeed.
	modunload malloc_align_tester >/dev/null 2>&1 || true
}

atf_init_test_cases() {
	atf_add_test_case aligned
}
