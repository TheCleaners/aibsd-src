# $NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors.
#
# SPDX-License-Identifier: BSD-2-Clause
#

# Sleeping threads never wake before the time they asked for, whatever
# the way they sleep, their scheduling class or the load.  Each case
# also prints how late the wakeups came (h_wakelat), the measurement
# the timer work compares before and after each change.

h=$(atf_get_srcdir)/h_wakelat

ncpu()
{
	sysctl -n hw.ncpuonline 2>/dev/null || sysctl -n hw.ncpu
}

atf_test_case absolute
absolute_head()
{
	atf_set "descr" "clock_nanosleep(TIMER_ABSTIME) never wakes early"
}
absolute_body()
{
	atf_check -s exit:0 -o save:out -e empty "$h" -t 2 -i 1000 -n 200
	cat out
}

atf_test_case relative
relative_head()
{
	atf_set "descr" "nanosleep never wakes early"
}
relative_body()
{
	atf_check -s exit:0 -o save:out -e empty "$h" -r -t 2 -i 1000 -n 200
	cat out
}

atf_test_case realtime_clock
realtime_clock_head()
{
	atf_set "descr" "Absolute sleeps on CLOCK_REALTIME never wake early"
}
realtime_clock_body()
{
	atf_check -s exit:0 -o save:out -e empty "$h" -c real -i 1000 -n 200
	cat out
}

atf_test_case fifo
fifo_head()
{
	atf_set "descr" "SCHED_FIFO sleepers never wake early"
	atf_set "require.user" "root"
}
fifo_body()
{
	atf_check -s exit:0 -o save:out -e empty \
	    "$h" -p fifo:10 -t 2 -i 1000 -n 200
	cat out
}

atf_test_case loaded
loaded_head()
{
	atf_set "descr" "Sleepers never wake early while every CPU spins"
	atf_set "require.user" "root"
}
loaded_body()
{
	atf_check -s exit:0 -o save:out -e empty \
	    "$h" -p fifo:10 -b "$(ncpu)" -t 2 -i 1000 -n 200
	cat out
}

atf_test_case frames
frames_head()
{
	atf_set "descr" "A 60 Hz periodic thread never wakes early"
}
frames_body()
{
	atf_check -s exit:0 -o save:out -e empty "$h" -i 16667 -n 60
	cat out
}

atf_init_test_cases()
{
	atf_add_test_case absolute
	atf_add_test_case relative
	atf_add_test_case realtime_clock
	atf_add_test_case fifo
	atf_add_test_case loaded
	atf_add_test_case frames
}
