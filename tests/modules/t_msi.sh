#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors.
#
# SPDX-License-Identifier: BSD-2-Clause
#

# Tests of a PCI MSI with several messages, run in the kernel by the
# msi_tester module.  They borrow an xHCI controller with nothing plugged
# in: in QEMU, -device qemu-xhci,id=spare,msi=on gives one.

idle()
{
	local usb hub

	for usb in $(drvctl -nl "$1"); do
		for hub in $(drvctl -nl "$usb"); do
			[ -z "$(drvctl -nl "$hub")" ] || return 1
		done
	done
}

borrow()
{
	local i xhci=

	for i in 0 1 2 3 4 5 6 7; do
		drvctl -nl xhci$i >/dev/null 2>&1 || continue
		if idle xhci$i; then
			xhci=xhci$i
		fi
	done
	[ -n "$xhci" ] || atf_skip "no xHCI controller without devices"

	drvctl -p $xhci device-parent >bus || atf_fail "$xhci has no parent"
	atf_check drvctl -d $xhci
}

run_test()
{
	[ "$(sysctl -n kern.securelevel)" -le 0 ] ||
	    atf_skip "the securelevel forbids loading a module"
	[ "$(sysctl -n hw.ncpuonline)" -gt 1 ] || atf_skip "needs two CPUs"

	borrow
	atf_check -e ignore \
	    modload $(atf_get_srcdir)/msi_tester/msi_tester.kmod
	if ! sysctl -q -w kern.msi_tester.run="$1"; then
		why=$(sysctl -n kern.msi_tester.result)
		if [ "$why" = "no device" ]; then
			atf_skip "the controller has only one message"
		fi
		atf_fail "$why"
	fi
}

give_back()
{
	# Not loaded when the body skipped; a cleanup must succeed.
	modunload msi_tester >/dev/null 2>&1
	if [ -s bus ]; then
		drvctl -r -a pci $(cat bus)
	fi
	return 0
}

atf_test_case vectors cleanup
vectors_head()
{
	atf_set "descr" "Each message of an MSI runs its own handler"
	atf_set "require.user" "root"
}
vectors_body()
{
	run_test vectors
}
vectors_cleanup()
{
	give_back
}

atf_test_case move cleanup
move_head()
{
	atf_set "descr" "The messages of an MSI move to another CPU together"
	atf_set "require.user" "root"
}
move_body()
{
	run_test move
}
move_cleanup()
{
	give_back
}

atf_test_case hold cleanup
hold_head()
{
	atf_set "descr" "A message without handler, or masked, waits for it"
	atf_set "require.user" "root"
}
hold_body()
{
	run_test hold
}
hold_cleanup()
{
	give_back
}

atf_init_test_cases()
{
	atf_add_test_case vectors
	atf_add_test_case move
	atf_add_test_case hold
}
