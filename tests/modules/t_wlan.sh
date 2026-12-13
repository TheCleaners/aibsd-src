#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors.
#
# SPDX-License-Identifier: BSD-2-Clause
#

# The 802.11 stack's kernel-side tests in the running kernel, with its
# locks, soft interrupts and callouts.  They need a kernel with the
# stack and wtap(4); without them the module does not load and the
# tests are skipped.

run_test() {
	modload $(atf_get_srcdir)/wlan_tester/wlan_tester.kmod
	if [ $? -ne 0 ]; then
		atf_skip "cannot load wlan_tester.kmod (no wtap(4) in this kernel?)"
	fi
	if ! sysctl -q -w kern.wlan_tester.run="$1"; then
		atf_fail "$(sysctl -n kern.wlan_tester.result)"
	fi
}

unload() {
	# Not loaded when the body skipped; a cleanup must succeed.
	modunload wlan_tester >/dev/null 2>&1 || true
}

atf_test_case ccmp cleanup
ccmp_head() {
	atf_set "descr" "CCMP known answers come out of the kernel's cipher"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
ccmp_body() {
	run_test ccmp
}
ccmp_cleanup() {
	unload
}

atf_test_case tkip cleanup
tkip_head() {
	atf_set "descr" "TKIP known answers come out of the kernel's cipher"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
tkip_body() {
	run_test tkip
}
tkip_cleanup() {
	unload
}

atf_test_case wep cleanup
wep_head() {
	atf_set "descr" "WEP known answers come out of the kernel's cipher"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
wep_body() {
	run_test wep
}
wep_cleanup() {
	unload
}

atf_test_case vap_clone cleanup
vap_clone_head() {
	atf_set "descr" "vaps are created on a wtap radio in each mode and destroyed with their radio"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
vap_clone_body() {
	run_test vap_clone
}
vap_clone_cleanup() {
	unload
}

atf_test_case scan_down cleanup
scan_down_head() {
	atf_set "descr" "a vap that scans is brought down, destroyed, and loses its radio"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
scan_down_body() {
	run_test scan_down
}
scan_down_cleanup() {
	unload
}

atf_test_case assoc_open cleanup
assoc_open_head() {
	atf_set "descr" "a station associates with an access point on a second radio and frames pass both ways"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
assoc_open_body() {
	run_test assoc_open
}
assoc_open_cleanup() {
	unload
}

atf_test_case assoc_ccmp cleanup
assoc_ccmp_head() {
	atf_set "descr" "with CCMP keys frames pass both ways; a repeated packet number and a wrong key are refused"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
assoc_ccmp_body() {
	run_test assoc_ccmp
}
assoc_ccmp_cleanup() {
	unload
}

atf_test_case assoc_tkip cleanup
assoc_tkip_head() {
	atf_set "descr" "with TKIP keys frames pass both ways; a repeated packet number and a wrong key are refused"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
assoc_tkip_body() {
	run_test assoc_tkip
}
assoc_tkip_cleanup() {
	unload
}

atf_test_case assoc_wep cleanup
assoc_wep_head() {
	atf_set "descr" "with a WEP key frames pass both ways; a wrong key is refused"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
assoc_wep_body() {
	run_test assoc_wep
}
assoc_wep_cleanup() {
	unload
}

atf_test_case rawtx cleanup
rawtx_head() {
	atf_set "descr" "a raw frame written to the radiotap tap is sent with its parameters"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
rawtx_body() {
	run_test rawtx
}
rawtx_cleanup() {
	unload
}

atf_test_case regdomain cleanup
regdomain_head() {
	atf_set "descr" "the regulatory domain and channel list of a radio are set with its vaps down and refused while one runs"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
regdomain_body() {
	run_test regdomain
}
regdomain_cleanup() {
	unload
}

atf_test_case mgt_pending cleanup
mgt_pending_head() {
	atf_set "descr" "a vap and a radio are destroyed while a station waits for the answer to its authentication request"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
mgt_pending_body() {
	run_test mgt_pending
}
mgt_pending_cleanup() {
	unload
}

atf_test_case swbmiss cleanup
swbmiss_head() {
	atf_set "descr" "the beacon miss timer runs under the com lock, is stopped when due and freed"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
swbmiss_body() {
	run_test swbmiss
}
swbmiss_cleanup() {
	unload
}

atf_test_case adhoc cleanup
adhoc_head() {
	atf_set "descr" "two stations form an IBSS and frames pass both ways"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
adhoc_body() {
	run_test adhoc
}
adhoc_cleanup() {
	unload
}

atf_test_case roam cleanup
roam_head() {
	atf_set "descr" "a station moves between two access points when the one it is with falls silent"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
roam_body() {
	run_test roam
}
roam_cleanup() {
	unload
}

atf_init_test_cases() {
	atf_add_test_case ccmp
	atf_add_test_case tkip
	atf_add_test_case wep
	atf_add_test_case vap_clone
	atf_add_test_case scan_down
	atf_add_test_case assoc_open
	atf_add_test_case assoc_ccmp
	atf_add_test_case assoc_tkip
	atf_add_test_case assoc_wep
	atf_add_test_case rawtx
	atf_add_test_case regdomain
	atf_add_test_case mgt_pending
	atf_add_test_case swbmiss
	atf_add_test_case adhoc
	atf_add_test_case roam
}
