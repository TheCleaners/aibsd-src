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

atf_test_case signal_name
signal_name_head() {
	atf_set "descr" "-s takes the names that kill takes, and numbers"
	atf_set "timeout" "60"
}
signal_name_body() {
	# The shell reports how sleep ended; that is not our subject.
	cat > got <<'EOF'
exec 2> /dev/null
trap 'echo USR1; exit 0' USR1
trap 'echo TERM; exit 0' TERM
while :; do sleep 0.1; done
EOF
	for s in USR1 usr1 SIGUSR1 sigusr1 30; do
		atf_check -s exit:124 -o inline:"USR1\n" \
		    timeout -s $s 1 sh ./got
	done
	atf_check -s exit:124 -o inline:"TERM\n" timeout -s TERM 1 sh ./got
	atf_check -s exit:64 -e match:"invalid signal" \
	    timeout -s NOSUCH 1 true
	atf_check -s exit:64 -e match:"invalid signal" timeout -s SIG 1 true
}

atf_init_test_cases() {
	atf_add_test_case expires
	atf_add_test_case own_group
	atf_add_test_case session_leader
	atf_add_test_case signal_name
}
