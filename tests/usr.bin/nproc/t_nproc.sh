#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case all
all_head() {
	atf_set "descr" "nproc --all counts the CPUs of the machine"
}
all_body() {
	atf_check -o inline:"$(sysctl -n hw.ncpu)\n" nproc --all
	atf_check -o inline:"$(sysctl -n hw.ncpuonline)\n" nproc
}

atf_test_case affinity
affinity_head() {
	atf_set "descr" "nproc counts the CPUs of its affinity only"
}
affinity_body() {
	[ "$(sysctl -n hw.ncpuonline)" -gt 1 ] || atf_skip "one CPU only"
	[ "$(id -u)" = 0 ] || [ "$(sysctl -n \
	    security.models.extensions.user_set_cpu_affinity)" != 0 ] ||
	    atf_skip "users may not set the affinity"
	atf_check -o inline:"1\n" schedctl -A 0 nproc
	atf_check -o inline:"2\n" schedctl -A 0,1 nproc
	atf_check -o inline:"$(sysctl -n hw.ncpu)\n" schedctl -A 0 nproc --all
}

atf_test_case ignore
ignore_head() {
	atf_set "descr" "nproc --ignore leaves at least one"
}
ignore_body() {
	local n=$(sysctl -n hw.ncpuonline)

	atf_check -o inline:"1\n" nproc --ignore=$n
	atf_check -o inline:"1\n" nproc --ignore=100000
	atf_check -o inline:"$n\n" nproc --ignore=0
	[ $n -lt 3 ] || atf_check -o inline:"$((n - 2))\n" nproc --ignore=2
	atf_check -s exit:1 -e not-empty nproc --ignore=x
	atf_check -s exit:1 -e not-empty nproc --ignore=-1
	atf_check -s exit:1 -e match:usage nproc 3
	[ ! -c /dev/full ] ||
	    atf_check -s exit:1 -e match:stdout -x "nproc > /dev/full"
}

atf_init_test_cases() {
	atf_add_test_case all
	atf_add_test_case affinity
	atf_add_test_case ignore
}
