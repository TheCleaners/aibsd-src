#!/bin/sh
#
# Copyright (c) 2027 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case lspci cleanup
lspci_head() {
	atf_set "descr" "A Linux program finds in sysfs what lspci reads" \
		"of the PCI devices"
	atf_set "require.user" "root"
}

lspci_body() {
	h_ensure_emul_exists
	[ -c /dev/pci0 ] || atf_skip "no PCI bus"
	mkdir sys
	atf_check mount_sysfs sysfs "$(pwd)/sys"
	atf_check -s exit:0 "$(atf_get_srcdir)/h_pcisysfs"
}

lspci_cleanup() {
	umount "$(pwd)/sys" 2>/dev/null || true
}

atf_init_test_cases() {
	atf_add_test_case lspci
}
