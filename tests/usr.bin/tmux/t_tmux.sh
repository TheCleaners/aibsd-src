# $NetBSD: t_tmux.sh,v 1.2 2012/05/19 07:30:37 jruoho Exp $
#
# Copyright (c) 2012 The NetBSD Foundation, Inc.
# All rights reserved.
#
# This code is derived from software contributed to The NetBSD Foundation
# by Jukka Ruohonen.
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
# THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
# ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
# TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
# PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
# BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
# CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
# SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
# INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
# CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
# ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.
#

stdincrash() {
	atf_check -s ignore -o ignore -e ignore -x \
	"\"tmux list-sessions 0<&-\" & sleep 2; kill $! >/dev/null 2>&1"
}

atf_test_case stdin
stdin_head() {
	atf_set "descr" "Test that tmux(1) does not crash the system " \
			"when stdin(4) is closed (PR kern/46463)"
}

stdin_body() {
	stdincrash
}

atf_test_case session cleanup
session_head() {
	atf_set "descr" "Test that a server starts and keeps a session, " \
			"to which the client passes its descriptors"
}

session_body() {
	export TMUX_TMPDIR="${PWD}"
	atf_check -s exit:0 -o empty -e empty \
	    tmux -f /dev/null new-session -d -s one "sleep 60"
	atf_check -s exit:0 -o match:"^one: 1 windows" -e empty \
	    tmux list-sessions
	atf_check -s exit:0 -o empty -e empty tmux kill-server
}

session_cleanup() {
	TMUX_TMPDIR="${PWD}" tmux kill-server 2>/dev/null || true
}

atf_init_test_cases()
{
	atf_add_test_case stdin
	atf_add_test_case session
}
