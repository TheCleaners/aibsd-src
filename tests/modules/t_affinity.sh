#	$NetBSD$
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Copyright (c) 2026 The aiBSD contributors.
# All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.
#

# The lwp_setaffinity(9) tests, run in the kernel by the affinity_tester
# module.

run_test() {
	if [ "$(sysctl -n hw.ncpuonline)" -lt 2 ]; then
		atf_skip "needs two CPUs"
	fi
	modload $(atf_get_srcdir)/affinity_tester/affinity_tester.kmod
	if [ $? -ne 0 ]; then
		# Refused where the securelevel forbids it; else a defect.
		if [ "$(sysctl -n kern.securelevel)" -gt 0 ]; then
			atf_skip "cannot load affinity_tester.kmod"
		fi
		atf_fail "cannot load affinity_tester.kmod"
	fi
	if ! sysctl -q -w kern.affinity_tester.run="$1"; then
		atf_fail "$(sysctl -n kern.affinity_tester.result)"
	fi
}

unload() {
	# Not loaded when the body skipped; a cleanup must succeed.
	modunload affinity_tester >/dev/null 2>&1 || true
}

atf_test_case self cleanup
self_head() {
	atf_set "descr" "A thread that restricts itself moves to the set and stays"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
self_body() {
	run_test self
}
self_cleanup() {
	unload
}

atf_test_case changepri cleanup
changepri_head() {
	atf_set "descr" "A change of priority does not undo a migration"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
changepri_body() {
	run_test changepri
}
changepri_cleanup() {
	unload
}

atf_test_case other cleanup
other_head() {
	atf_set "descr" "A sleeping thread restricted by another wakes up in the set"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
other_body() {
	run_test other
}
other_cleanup() {
	unload
}

atf_test_case idle cleanup
idle_head() {
	atf_set "descr" "A thread restricted before it is made runnable starts in the set"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
idle_body() {
	run_test idle
}
idle_cleanup() {
	unload
}

atf_test_case bound cleanup
bound_head() {
	atf_set "descr" "A thread bound to one CPU by kthread_create is refused"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
bound_body() {
	run_test bound
}
bound_cleanup() {
	unload
}

atf_test_case offline cleanup
offline_head() {
	atf_set "descr" "The only CPU of a restricted kernel thread cannot be set offline or put in a processor set"
	atf_set "require.user" "root"
	atf_set "require.progs" "cpuctl psrset"
	atf_set "timeout" "300"
}
offline_body() {
	run_test hold
	cpu=$(sysctl -n kern.affinity_tester.cpu)
	atf_check -s not-exit:0 -o ignore -e ignore cpuctl offline "$cpu"
	set=$(psrset -c)
	echo "$set" > psrset.id
	atf_check -s not-exit:0 -o ignore -e ignore psrset -a "$set" "$cpu"
	if ! sysctl -q -w kern.affinity_tester.run=release; then
		atf_fail "$(sysctl -n kern.affinity_tester.result)"
	fi
}
offline_cleanup() {
	cpu=$(sysctl -n kern.affinity_tester.cpu 2>/dev/null)
	if [ -n "$cpu" ] && [ "$cpu" -ge 0 ]; then
		cpuctl online "$cpu" >/dev/null 2>&1
		sysctl -q -w kern.affinity_tester.run=release
	fi
	if [ -f psrset.id ]; then
		psrset -d "$(cat psrset.id)" >/dev/null 2>&1
	fi
	unload
}

atf_init_test_cases() {
	atf_add_test_case self
	atf_add_test_case changepri
	atf_add_test_case other
	atf_add_test_case idle
	atf_add_test_case bound
	atf_add_test_case offline
}
