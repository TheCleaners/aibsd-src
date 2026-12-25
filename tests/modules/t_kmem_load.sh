#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause

# The loads of the kmem_load module, each for a moment: they end, and what
# the allocator counts fits what they do.

load()
{
	atf_check -s exit:0 -o save:out -e empty \
	    $(atf_get_srcdir)/h_kmem_load -l 0.2 "$@"
	cat out
}

# column NAME: its value in the last line
column()
{
	awk -v name="$1" 'NR == 1 { for (i = 1; i <= NF; i++)
		if ($i == name) c = i }
	    END { if (c) print $c + 0; else print "missing" }' out
}

# expect NAME < NUMBER, or >
expect()
{
	local value

	value=$(column "$1")
	[ "$value" != missing ] || atf_fail "no column $1"
	awk -v v="$value" -v op="$2" -v n="$3" \
	    'BEGIN { exit !(op == "<" ? v < n : v > n) }' ||
	    atf_fail "$1 is $value, not $2 $3"
}

atf_test_case patterns
patterns_head()
{
	atf_set descr "Each pattern runs with every number of threads"
	atf_set require.user root
	atf_set timeout 300
}
patterns_body()
{
	load
	for p in same burst mixed; do
		atf_check -o not-empty grep "^$p " out
	done
	# More threads than CPUs have nowhere to go.
	atf_check -s not-exit:0 -e match:"CPUs" \
	    $(atf_get_srcdir)/h_kmem_load -c 0 -t 2
}

atf_test_case counts
counts_head()
{
	atf_set descr "The counters tell the patterns apart"
	atf_set require.user root
	atf_set timeout 300
}
counts_body()
{
	# A CPU that frees what it had just allocated keeps to its groups.
	load -p same -t 1 -s 64
	expect depot "<" 5
	# 200 objects are 13 groups each way, 130 for 1000.
	load -p burst -t 1 -s 64 -b 200
	expect depot ">" 50

	if [ "$(sysctl -n hw.ncpuonline)" -lt 2 ]; then
		return
	fi
	load -x -p burst -t 2 -s 64 -b 5000
	expect xcpu% "<" 5
	load -x -p cross -t 2 -s 64
	expect xcpu% ">" 95
	expect gcpu% ">" 80
}

# first_cpus LIST: the first two of a list like 0-5,12-17
first_cpus()
{
	echo "$1" | tr , '\n' | awk -F- '
		{ for (i = $1; i <= (NF > 1 ? $2 : $1) && n < 2; i++)
			printf("%s%d", n++ ? " " : "", i) }'
}

atf_test_case depots
depots_head()
{
	atf_set descr "CPUs get groups from those they share a cache with, " \
	    "and from others if there are none"
	atf_set require.user root
	atf_set timeout 60
}
depots_body()
{
	count=$(sysctl -n kern.sched.llc.count)
	[ "${count:-0}" -ge 2 ] ||
	    atf_skip "needs CPUs with different last level caches"
	set -- $(first_cpus "$(sysctl -n kern.sched.llc.llc0.cpus)") \
	    $(first_cpus "$(sysctl -n kern.sched.llc.llc1.cpus)")
	[ $# -eq 4 ] || atf_skip "needs two CPUs at each cache"

	# Two pairs, each at one cache.
	load -p cross -s 64 -t 4 -c $1,$2,$3,$4
	expect gcpu% ">" 80
	expect gllc% "<" 5

	# One pair across: the groups are found all the same.
	load -p cross -s 64 -t 2 -c $1,$3
	expect gllc% ">" 80
	expect pool "<" 5
}

atf_init_test_cases()
{
	atf_add_test_case patterns
	atf_add_test_case counts
	atf_add_test_case depots
}
