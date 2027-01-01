#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# sysmon_wdog(9)'s kernel tickle, with the watchdog of the wdog_tester module.

module=wdog_tester

get()
{
	sysctl -n kern.wdog_tester.$1
}

atf_test_case thread cleanup
thread_head()
{
	atf_set "descr" "SMW_THREAD_TICKLE: tickled from a thread only," \
	    "also while the console prints"
	atf_set "require.user" "root"
	atf_set "timeout" "60"
}
thread_body()
{
	[ "$(sysctl -n kern.securelevel)" -le 0 ] ||
	    atf_skip "the securelevel forbids loading a module"
	modload $(atf_get_srcdir)/$module/$module.kmod 2>load.err || {
		cat load.err
		atf_skip "can't load $module"
	}
	wdogctl -k -p 2 fakewdog0 || atf_skip "another watchdog is running"
	touch armed

	i=0
	while [ $(($(get ticks) + $(get bad))) -lt 2 ]; do
		i=$((i + 1))
		[ $i -le 100 ] || atf_fail "the kernel tickle does not come"
		sleep 0.2
	done
	for i in 1 2 3 4 5; do
		atf_check -o ignore sysctl -w kern.wdog_tester.print=1
	done
	atf_check -o inline:"0\n" sysctl -n kern.wdog_tester.bad

	atf_check -o ignore wdogctl -d
	rm armed
	atf_check modunload $module
}
thread_cleanup()
{
	# Never disarm a watchdog that is not ours.
	[ ! -f armed ] || wdogctl -d >/dev/null 2>&1
	modunload $module >/dev/null 2>&1 || true
}

atf_init_test_cases()
{
	atf_add_test_case thread
}
