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

# The taskqueue(9) tests, run in the kernel by the taskqueue_tester
# module.

run_test() {
	modload $(atf_get_srcdir)/taskqueue_tester/taskqueue_tester.kmod
	if [ $? -ne 0 ]; then
		# Refused where the securelevel forbids it; else a defect.
		if [ "$(sysctl -n kern.securelevel)" -gt 0 ]; then
			atf_skip "cannot load taskqueue_tester.kmod"
		fi
		atf_fail "cannot load taskqueue_tester.kmod"
	fi
	if ! sysctl -q -w kern.taskqueue_tester.run="$1"; then
		atf_fail "$(sysctl -n kern.taskqueue_tester.result)"
	fi
}

unload() {
	# Not loaded when the body skipped; a cleanup must succeed.
	modunload taskqueue_tester >/dev/null 2>&1 || true
}

atf_test_case basic cleanup
basic_head() {
	atf_set "descr" "A task runs once for several enqueues and is told how many; cancel reports them"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
basic_body() {
	run_test basic
}
basic_cleanup() {
	unload
}

atf_test_case basic_fast cleanup
basic_fast_head() {
	atf_set "descr" "The same on a queue with a spin mutex"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
basic_fast_body() {
	run_test basic_fast
}
basic_fast_cleanup() {
	unload
}

atf_test_case priority cleanup
priority_head() {
	atf_set "descr" "Tasks run by priority, then in the order of their enqueueing"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
priority_body() {
	run_test priority
}
priority_cleanup() {
	unload
}

atf_test_case block cleanup
block_head() {
	atf_set "descr" "A block keeps idle threads idle; a task can be drained under it"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
block_body() {
	run_test block
}
block_cleanup() {
	unload
}

atf_test_case drain cleanup
drain_head() {
	atf_set "descr" "Drain waits for a running task; cancel reports it busy"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
drain_body() {
	run_test drain
}
drain_cleanup() {
	unload
}

atf_test_case drain_cancel cleanup
drain_cancel_head() {
	atf_set "descr" "A drain of a queued task returns when the task is cancelled"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
drain_cancel_body() {
	run_test drain_cancel
}
drain_cancel_cleanup() {
	unload
}

atf_test_case quiesce cleanup
quiesce_head() {
	atf_set "descr" "Quiesce waits for a task that enqueues itself"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
quiesce_body() {
	run_test quiesce
}
quiesce_cleanup() {
	unload
}

atf_test_case timeout cleanup
timeout_head() {
	atf_set "descr" "Timeout tasks: fire, cancel, reschedule, drain, free"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
timeout_body() {
	run_test timeout
}
timeout_cleanup() {
	unload
}

atf_test_case timeout_fast cleanup
timeout_fast_head() {
	atf_set "descr" "Timeout tasks on a queue with a spin mutex"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
timeout_fast_body() {
	run_test timeout_fast
}
timeout_fast_cleanup() {
	unload
}

atf_test_case system cleanup
system_head() {
	atf_set "descr" "The system queues, thread callbacks and taskqueue_member"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
system_body() {
	run_test system
}
system_cleanup() {
	unload
}

atf_test_case cpuset cleanup
cpuset_head() {
	atf_set "descr" "The threads of a queue keep to the CPU set they were started with"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
cpuset_body() {
	run_test cpuset
}
cpuset_cleanup() {
	unload
}

atf_test_case parallel cleanup
parallel_head() {
	atf_set "descr" "A queue with two threads runs two tasks at once"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
parallel_body() {
	run_test parallel
}
parallel_cleanup() {
	unload
}

atf_test_case free_runs cleanup
free_runs_head() {
	atf_set "descr" "Freeing a queue runs the tasks on it"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
free_runs_body() {
	run_test free_runs
}
free_runs_cleanup() {
	unload
}

atf_test_case stress cleanup
stress_head() {
	atf_set "descr" "Threads enqueue, cancel, drain and block at once; every enqueue is accounted for"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
stress_body() {
	run_test stress
}
stress_cleanup() {
	unload
}

atf_test_case stress_fast cleanup
stress_fast_head() {
	atf_set "descr" "The same on a queue with a spin mutex"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
stress_fast_body() {
	run_test stress_fast
}
stress_fast_cleanup() {
	unload
}

atf_init_test_cases() {
	atf_add_test_case basic
	atf_add_test_case basic_fast
	atf_add_test_case priority
	atf_add_test_case block
	atf_add_test_case drain
	atf_add_test_case drain_cancel
	atf_add_test_case quiesce
	atf_add_test_case timeout
	atf_add_test_case timeout_fast
	atf_add_test_case system
	atf_add_test_case cpuset
	atf_add_test_case parallel
	atf_add_test_case free_runs
	atf_add_test_case stress
	atf_add_test_case stress_fast
}
