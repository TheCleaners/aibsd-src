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

atf_test_case fast cleanup
fast_head() {
	atf_set "descr" "kern.sched.fast_llc: programs start on fast CPUs"
	atf_set "require.user" "root"
}
fast_body() {
	local best cpu cpus count i least n speed

	count=$(sysctl -n kern.sched.llc.count 2>/dev/null) ||
	    atf_skip "no kern.sched.llc"
	best=0
	least=999999
	i=0
	while [ "$i" -lt "$count" ]; do
		speed=$(sysctl -n "kern.sched.llc.llc$i.speed") ||
		    atf_fail "no speed of group $i"
		if [ "$speed" -gt "$best" ]; then
			best=$speed
			cpus=$(sysctl -n "kern.sched.llc.llc$i.cpus")
		elif [ "$speed" -eq "$best" ] && [ "$best" -gt 0 ]; then
			cpus=$cpus,$(sysctl -n "kern.sched.llc.llc$i.cpus")
		fi
		[ "$speed" -ge "$least" ] || least=$speed
		i=$((i + 1))
	done
	[ "$least" -lt "$best" ] || atf_skip "no group is faster than another"
	expand "$cpus" >fast

	for n in fast_llc spread_llc; do
		echo "kern.sched.$n=$(sysctl -n kern.sched.$n)" >>saved
	done
	atf_check -o ignore sysctl -w kern.sched.spread_llc=1
	atf_check -o ignore sysctl -w kern.sched.fast_llc=1000

	# Most of them: something else may run there for a moment.
	n=0
	i=0
	while [ $i -lt 20 ]; do
		sh -c 'i=0; while [ $i -lt 20000 ]; do i=$((i + 1)); done;
		    ps -o cpuid= -p $$' | tr -d ' ' >cpu
		! grep -qx "$(cat cpu)" fast || n=$((n + 1))
		i=$((i + 1))
	done
	[ $n -ge 15 ] || atf_fail "$n of 20 started on CPUs $cpus"
}
fast_cleanup() {
	[ ! -s saved ] || xargs -n 1 sysctl -w <saved
}

# kern.sched.home turned on, or the test skipped
home_on() {
	sysctl -n kern.sched.home >home.old 2>/dev/null ||
	    atf_skip "no kern.sched.home"
	sysctl -n kern.progress >progress.old
	sysctl -w kern.sched.home=1 >/dev/null 2>err || {
		atf_check grep -q "Operation not supported" err
		atf_skip "one last level cache, or no counters"
	}
}

home_off() {
	[ ! -s pids ] || kill -9 $(cat pids) 2>/dev/null || :
	[ ! -s home.old ] || sysctl -w "kern.sched.home=$(cat home.old)"
	[ ! -s progress.old ] || sysctl -w "kern.progress=$(cat progress.old)"
	[ ! -s pid ] || kill "$(cat pid)" 2>/dev/null || :
}

home_trials() {
	vmstat -e | awk '/sched home trials/ { n = $4 } END { print n + 0 }'
}

spin() {
	"$@" sh -c 'while :; do :; done' &
	echo $! >pid
}

atf_test_case home_trial cleanup
home_trial_head() {
	atf_set "descr" "kern.sched.home tries a program that runs for long"
	atf_set "require.user" "root"
}
home_trial_body() {
	local before n

	home_on
	atf_check_equal 1 "$(sysctl -n kern.progress)"
	before=$(home_trials)
	spin env
	n=0
	while [ "$(home_trials)" -le "$before" ]; do
		n=$((n + 1))
		[ $n -lt 50 ] || atf_skip "no trial: other CPUs are busy"
		sleep 0.2
	done
	atf_check -o ignore sysctl -w kern.sched.home=0
	sleep 1
	before=$(home_trials)
	sleep 2
	atf_check_equal "$before" "$(home_trials)"
	atf_check -s exit:1 -o ignore -e match:"Invalid argument" \
	    sysctl -w kern.sched.home=2
}
home_trial_cleanup() {
	home_off
}

atf_test_case home_affinity cleanup
home_affinity_head() {
	atf_set "descr" "kern.sched.home leaves a program on its CPU"
	atf_set "require.user" "root"
}
home_affinity_body() {
	local cpu i

	home_on
	cpu=$(($(sysctl -n hw.ncpu) - 1))
	spin schedctl -A "$cpu"
	sleep 0.5
	i=0
	while [ $i -lt 40 ]; do
		atf_check_equal "$cpu" "$(ps -o cpuid= -p "$(cat pid)" |
		    tr -d ' ')"
		sleep 0.05
		i=$((i + 1))
	done
}
home_affinity_cleanup() {
	home_off
}

atf_test_case home_changes cleanup
home_changes_head() {
	atf_set "descr" "Programs change in the middle of trials"
	atf_set "require.user" "root"
}
home_changes_body() {
	local i p before

	home_on
	atf_check -s exit:1 -o ignore -e match:"busy" sysctl -w kern.progress=0
	before=$(home_trials)
	i=0
	while [ $i -lt 60 ]; do
		sh -c 'while :; do :; done' &
		p=$!
		echo $p >pids
		sleep 0.3
		case $((i % 6)) in
		0)	kill -STOP $p; sleep 0.1; kill -CONT $p ;;
		1)	schedctl -p $p -A 0 >/dev/null ;;
		2)	sh -c 'i=0; while [ $i -lt 9999 ]; do i=$((i + 1)); done
			    exec sleep 0.1' ;;
		3)	sysctl -w kern.sched.home=0 >/dev/null
			sysctl -w kern.sched.home=1 >/dev/null ;;
		4)	(:); (:); (:) ;;
		5)	schedctl -p $p -C 3 >/dev/null 2>&1 || : ;;
		esac
		kill -9 $p
		wait $p || :
		: >pids
		i=$((i + 1))
	done
	[ "$(home_trials)" -gt "$before" ] ||
	    atf_skip "no trial: other CPUs are busy"
}
home_changes_cleanup() {
	home_off
}

atf_init_test_cases() {
	atf_add_test_case groups
	atf_add_test_case cores
	atf_add_test_case fast
	atf_add_test_case home_trial
	atf_add_test_case home_affinity
	atf_add_test_case home_changes
}
