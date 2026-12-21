# $NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors.
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case expires
expires_head() {
	atf_set "descr" "A command that outlasts its time is ended;" \
	    "one that does not keeps its exit status"
}
expires_body() {
	atf_check -s exit:124 timeout 1 sleep 30
	atf_check -s exit:0 timeout 30 true
	atf_check -s exit:3 timeout 30 sh -c 'exit 3'
}

atf_test_case own_group
own_group_head() {
	atf_set "descr" "A command that has left timeout's process group" \
	    "is ended all the same"
	atf_set "timeout" "30"
}
own_group_body() {
	atf_check -s exit:124 timeout 1 "$(atf_get_srcdir)/h_newpgrp"
	# With -f the command alone is signalled, in whatever group.
	atf_check -s exit:124 timeout -f 1 "$(atf_get_srcdir)/h_newpgrp"
}

atf_test_case session_leader
session_leader_head()
{
	atf_set "descr" "timeout works when it leads a session (setpgid is EPERM)"
}
session_leader_body()
{
	atf_check -s exit:0 "$(atf_get_srcdir)/h_sessleader" timeout 5 true
	atf_check -s exit:124 "$(atf_get_srcdir)/h_sessleader" timeout 1 sleep 10
}

atf_init_test_cases() {
	atf_add_test_case expires
	atf_add_test_case own_group
	atf_add_test_case session_leader
}
