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
	[ ! -s home.old ] || sysctl -w "kern.sched.home=$(cat home.old)"
	[ ! -s progress.old ] || sysctl -w "kern.progress=$(cat progress.old)"
	[ ! -s pid ] || kill -9 "$(cat pid)" 2>/dev/null || :
}

# How often a program was sent elsewhere to see how it does there
home_trials() {
	vmstat -e | awk '/sched home (trials|guess)/ { n += $(NF - 2) }
	    END { print n + 0 }'
}

# A program that waits for memory much of the time, unless the cache is
# large: where the CPUs count that, others may well be left where they are.
spin() {
	[ -x prog ] || cp /usr/bin/awk prog
	"$@" ./prog 'BEGIN { x = 1
		while (1) { x = (x * 16807) % 2147483647; c[x % 700000]++ } }' &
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
		spin env
		p=$(cat pid)
		sleep $((i % 5 == 0 ? 2 : 0)).3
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
		: >pid
		i=$((i + 1))
	done
	[ "$(home_trials)" -gt "$before" ] ||
	    atf_skip "no trial: other CPUs are busy"
}
home_changes_cleanup() {
	home_off
}

# The program of spin() waited, the CPUs count that, the caches differ and
# nothing else is running: then it must have been sent to the larger one.
home_must() {
	local n

	n=$(sysctl -nr "kern.proc_progress.$(cat pid)" |
	    od -An -v -tu8 -j24 -N8 | tr -d ' ')
	[ "${n:-0}" -gt 0 ] || return 1
	n=$(sysctl kern.sched.llc | awk '/size/ && $NF > 0 { s[$NF] = 1 }
	    END { for (i in s) n++; print n + 0 }')
	[ "$n" -gt 1 ] || return 1
	sysctl -n vm.loadavg | awk '{ exit $1 > 1.5 }'
}

home_known() {
	vmstat -e | awk '/sched home known/ { n = $4 } END { print n + 0 }'
}

atf_test_case home_file cleanup
home_file_head() {
	atf_set "descr" "What was found is kept for the file of a program"
	atf_set "require.user" "root"
}
home_file_body() {
	local before found i n p

	home_on
	cp /usr/bin/awk prog
	found() {
		vmstat -e | awk '/sched home (better|guessed)/ { n += $(NF - 2) }
		    END { print n + 0 }'
	}
	before=$(found)
	spin nice -n 0
	n=0
	while [ "$(found)" -le "$before" ]; do
		n=$((n + 1))
		if [ $n -ge 100 ]; then
			! home_must || atf_fail "it was left where it waits"
			atf_skip "found no home for it"
		fi
		sleep 0.2
	done
	# Once is not enough to be remembered.
	sleep 12
	kill -9 "$(cat pid)"
	wait "$(cat pid)" || :

	# The larger cache is only for one alone: others may be busy there.
	before=$(home_known)
	i=0
	while [ "$(home_known)" -le "$before" ]; do
		i=$((i + 1))
		[ $i -lt 7 ] || atf_fail "the next one did not begin there"
		# Whoever starts it.
		env ./prog 'BEGIN { }'
		sleep 0.1
	done

	# A file that was written to is another program.
	sleep 1
	cp /bin/ls prog
	cat /usr/bin/awk >prog
	before=$(home_known)
	i=0
	while [ $i -lt 5 ]; do
		./prog 'BEGIN { }'
		i=$((i + 1))
	done
	[ "$(home_known)" -le $((before + 1)) ] ||
	    atf_fail "a new file has the home of the old one"
}
home_file_cleanup() {
	home_off
}

atf_init_test_cases() {
	atf_add_test_case groups
	atf_add_test_case cores
	atf_add_test_case fast
	atf_add_test_case home_trial
	atf_add_test_case home_affinity
	atf_add_test_case home_changes
	atf_add_test_case home_file
}
