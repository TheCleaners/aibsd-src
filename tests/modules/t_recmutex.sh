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

# The recmutex(9) tests, run in the kernel by the recmutex_tester
# module.

run_test() {
	modload $(atf_get_srcdir)/recmutex_tester/recmutex_tester.kmod
	if [ $? -ne 0 ]; then
		# Refused where the securelevel forbids it; else a defect.
		if [ "$(sysctl -n kern.securelevel)" -gt 0 ]; then
			atf_skip "cannot load recmutex_tester.kmod"
		fi
		atf_fail "cannot load recmutex_tester.kmod"
	fi
	if ! sysctl -q -w kern.recmutex_tester.run="$1"; then
		atf_fail "$(sysctl -n kern.recmutex_tester.result)"
	fi
}

unload() {
	# Not loaded when the body skipped; a cleanup must succeed.
	modunload recmutex_tester >/dev/null 2>&1 || true
}

atf_test_case basic cleanup
basic_head() {
	atf_set "descr" "The holder enters again and others wait until it has left as often"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
basic_body() {
	run_test basic
}
basic_cleanup() {
	unload
}

atf_test_case sleep cleanup
sleep_head() {
	atf_set "descr" "A sleep on an address gives the mutex up and ends with wakeup or the timeout"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
sleep_body() {
	run_test sleep
}
sleep_cleanup() {
	unload
}

atf_test_case cv cleanup
cv_head() {
	atf_set "descr" "A wait gives the mutex up and takes it back"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
cv_body() {
	run_test cv
}
cv_cleanup() {
	unload
}

atf_test_case softint cleanup
softint_head() {
	atf_set "descr" "A soft interrupt waits for the holder and recurses itself"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
softint_body() {
	run_test softint
}
softint_cleanup() {
	unload
}

atf_test_case stress cleanup
stress_head() {
	atf_set "descr" "Threads enter to random depths; the holder is alone"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
stress_body() {
	run_test stress
}
stress_cleanup() {
	unload
}

atf_init_test_cases() {
	atf_add_test_case basic
	atf_add_test_case sleep
	atf_add_test_case cv
	atf_add_test_case softint
	atf_add_test_case stress
}
