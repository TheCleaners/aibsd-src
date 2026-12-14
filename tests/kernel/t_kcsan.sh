# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#
# KCSAN self-test (kern.kcsan.selftest), the repeatable failing variants
# of the checker: the race decision on fixed pairs of accesses, and the
# detector on a test watch -- a plain read against an atomic write must
# be caught, the same read marked must not.  Run in both modes of
# kern.kcsan.plain_writes_atomic.  Skipped on kernels without KCSAN.

kcsan_require()
{
	sysctl -q kern.kcsan.selftest >/dev/null 2>&1 ||
	    atf_skip "kernel without KCSAN"
}

kcsan_mode()
{
	sysctl -n kern.kcsan.plain_writes_atomic >saved_mode
	atf_check -s exit:0 -o ignore \
	    sysctl -w kern.kcsan.plain_writes_atomic=$1
	atf_check -s exit:0 -o ignore sysctl -w kern.kcsan.selftest=1
}

kcsan_restore()
{
	[ -s saved_mode ] &&
	    sysctl -w kern.kcsan.plain_writes_atomic=$(cat saved_mode) \
	    >/dev/null
	return 0
}

atf_test_case selftest cleanup
selftest_head()
{
	atf_set "descr" "KCSAN self-test, default mode"
	atf_set "require.user" "root"
}
selftest_body()
{
	kcsan_require
	kcsan_mode 1
}
selftest_cleanup()
{
	kcsan_restore
}

atf_test_case selftest_strict cleanup
selftest_strict_head()
{
	atf_set "descr" "KCSAN self-test, plain_writes_atomic=0"
	atf_set "require.user" "root"
}
selftest_strict_body()
{
	kcsan_require
	kcsan_mode 0
}
selftest_strict_cleanup()
{
	kcsan_restore
}

atf_init_test_cases()
{
	atf_add_test_case selftest
	atf_add_test_case selftest_strict
}
