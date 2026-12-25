#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#

# print the CPUs of a list like "0-5,12-17", one a line
expand() {
	local r
	local IFS=,

	for r in $1; do
		seq "${r%-*}" "${r#*-}"
	done
}

atf_test_case groups
groups_head() {
	atf_set "descr" "kern.sched.llc has every CPU in one group"
}
groups_body() {
	local count i cpus

	count=$(sysctl -n kern.sched.llc.count 2>/dev/null) ||
	    atf_skip "no kern.sched.llc"
	[ "$count" -ge 1 ] || atf_fail "$count groups"

	: >found
	i=0
	while [ "$i" -lt "$count" ]; do
		cpus=$(sysctl -n "kern.sched.llc.llc$i.cpus") ||
		    atf_fail "no group $i"
		expand "$cpus" >>found
		atf_check -o match:'^[0-9]+$' \
		    sysctl -n "kern.sched.llc.llc$i.size"
		i=$((i + 1))
	done
	atf_check -s exit:1 -o ignore -e ignore \
	    sysctl -n "kern.sched.llc.llc$count.cpus"

	seq 0 $(($(sysctl -n hw.ncpu) - 1)) >want
	sort -n found >sorted
	atf_check cmp want sorted
}

atf_test_case cores
cores_head() {
	atf_set "descr" "the cores of a group by speed are CPUs of the group"
}
cores_body() {
	local count cores i known

	count=$(sysctl -n kern.sched.llc.count 2>/dev/null) ||
	    atf_skip "no kern.sched.llc"

	known=false
	i=0
	while [ "$i" -lt "$count" ]; do
		cores=$(sysctl -n "kern.sched.llc.llc$i.cores") ||
		    atf_fail "no cores in group $i"
		expand "$(sysctl -n "kern.sched.llc.llc$i.cpus")" | sort >cpus
		i=$((i + 1))
		[ -n "$cores" ] || continue
		known=true
		echo "$cores" | tr , '\n' | sort >list
		atf_check uniq -d list
		atf_check comm -23 list cpus
	done
	$known || atf_skip "no core is known to be faster than another"
}

atf_init_test_cases() {
	atf_add_test_case groups
	atf_add_test_case cores
}
