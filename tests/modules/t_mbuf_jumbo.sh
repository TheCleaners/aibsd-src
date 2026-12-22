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

# The jumbo mbuf cluster tests, run in the kernel by the mbuf_jumbo_tester
# module.

run_test() {
	modload $(atf_get_srcdir)/mbuf_jumbo_tester/mbuf_jumbo_tester.kmod
	if [ $? -ne 0 ]; then
		# Refused where the securelevel forbids it; else a defect.
		if [ "$(sysctl -n kern.securelevel)" -gt 0 ]; then
			atf_skip "cannot load mbuf_jumbo_tester.kmod"
		fi
		atf_fail "cannot load mbuf_jumbo_tester.kmod"
	fi
	if ! sysctl -q -w kern.mbuf_jumbo_tester.run="$1"; then
		atf_fail "$(sysctl -n kern.mbuf_jumbo_tester.result)"
	fi
}

unload() {
	# Not loaded when the body skipped; a cleanup must succeed.
	modunload mbuf_jumbo_tester >/dev/null 2>&1 || true
}

atf_test_case class cleanup
class_head() {
	atf_set "descr" "A page-size cluster is one writable buffer of a page"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
class_body() {
	run_test class
}
class_cleanup() {
	unload
}

atf_test_case pools cleanup
pools_head() {
	atf_set "descr" "A freed cluster goes back to the pool of its size"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
pools_body() {
	run_test pools
}
pools_cleanup() {
	unload
}

atf_test_case get2 cleanup
get2_head() {
	atf_set "descr" "m_get2 gives the smallest of mbuf, cluster and page-size cluster that fits"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
get2_body() {
	run_test get2
}
get2_cleanup() {
	unload
}

atf_test_case share cleanup
share_head() {
	atf_set "descr" "Copies share a page-size cluster, which is freed with the last of them"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
share_body() {
	run_test share
}
share_cleanup() {
	unload
}

atf_test_case stress cleanup
stress_head() {
	atf_set "descr" "Threads take, fill, copy and free clusters of both sizes at once"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
stress_body() {
	run_test stress
}
stress_cleanup() {
	unload
}

atf_test_case limit
limit_head() {
	atf_set "descr" "The limit of the page-size clusters is visible, follows nmbclusters and can only be raised"
	atf_set "require.user" "root"
}
limit_body() {
	n=$(sysctl -n kern.mbuf.nmbjumbop)
	if [ "$n" -eq 0 ]; then
		atf_skip "a page is no larger than a cluster here"
	fi
	c=$(sysctl -n kern.mbuf.nmbclusters)
	mcl=$(sysctl -n kern.mbuf.mclbytes)
	pg=$(sysctl -n hw.pagesize)
	atf_check_equal "$n" "$((c * mcl / pg))"
	atf_check -s not-exit:0 -e ignore \
	    sysctl -q -w kern.mbuf.nmbjumbop=$((n - 1))
	atf_check -s exit:0 sysctl -q -w kern.mbuf.nmbjumbop=$n
	# Without -v, vmstat leaves out a pool nobody has used yet.
	atf_check -s exit:0 -o match:mjumpgpl vmstat -mv
}

atf_init_test_cases() {
	atf_add_test_case class
	atf_add_test_case pools
	atf_add_test_case get2
	atf_add_test_case share
	atf_add_test_case stress
	atf_add_test_case limit
}
