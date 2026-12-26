# $NetBSD: t_procpath.sh,v 1.1 2017/12/10 15:37:54 christos Exp $
#
# Copyright (c) 2017 The NetBSD Foundation, Inc.
# All rights reserved.
#
# This code is derived from software contributed to The NetBSD Foundation
# by Christos Zoulas.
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

HELPER=$(atf_get_srcdir)/h_getprocpath
INTERP=$(atf_get_srcdir)/h_interpreter

atf_test_case absolute_proc
absolute_proc_head()
{
	atf_set "descr" "Test absolute process argv0"
}
absolute_proc_body()
{
	atf_check -s exit:0 -o "inline:${HELPER}\n" -e "inline:" \
		${HELPER} -1
}

atf_test_case interpeter_proc
interpreter_proc_head()
{
	atf_set "descr" "Test interpreter proc contains interpreter"
}
interpreter_proc_body()
{
	atf_check -s exit:0 -o "inline:/bin/sh\n" -e "inline:" \
		${INTERP} interpreter ${HELPER}
}

atf_test_case relative_proc
relative_proc_head()
{
	atf_set "descr" "Test that masking the trapped signal get reset"
}
relative_proc_body()
{
	atf_check -s exit:0 -o "inline:" -e "inline:" \
		${INTERP} dot ${HELPER}
}

# A program reached through symbolic links is recorded by its own
# path: the path a process reports (KERN_PROC_PATHNAME) and the one
# the dynamic linker gets for $ORIGIN (AT_SUN_EXECNAME).  The command
# name stays the name it was run by.
atf_test_case symlink_proc
symlink_proc_head()
{
	atf_set "descr" "Test a program run through a symbolic link"
}
symlink_proc_body()
{
	real=$(realpath ${HELPER})
	ln -s ${HELPER} link
	atf_check -s exit:0 -o "inline:${real}\n" -e "inline:" ./link -1
	atf_check -s exit:0 -o "inline:${real}\n" -e "inline:" \
		$(pwd)/link -1
}

atf_test_case symlink_chain_proc
symlink_chain_proc_head()
{
	atf_set "descr" "Test a program run through a chain of relative" \
		"symbolic links"
}
symlink_chain_proc_body()
{
	real=$(realpath ${HELPER})
	mkdir a b
	ln -s ${HELPER} a/first
	ln -s ../a/first b/second
	atf_check -s exit:0 -o "inline:${real}\n" -e "inline:" b/second -1
}

atf_test_case symlink_dir_proc
symlink_dir_proc_head()
{
	atf_set "descr" "Test a program run through a symbolic link to" \
		"its directory"
}
symlink_dir_proc_body()
{
	real=$(realpath ${HELPER})
	ln -s $(dirname ${HELPER}) dir
	atf_check -s exit:0 -o "inline:${real}\n" -e "inline:" \
		dir/$(basename ${HELPER}) -1
}

atf_test_case symlink_execname
symlink_execname_head()
{
	atf_set "descr" "Test the dynamic linker's executable name for a" \
		"program run through a symbolic link"
}
symlink_execname_body()
{
	real=$(realpath ${HELPER})
	ln -s ${HELPER} link
	atf_check -s exit:0 -o "inline:${real}\n" -e "inline:" ./link -x
}

atf_test_case symlink_comm
symlink_comm_head()
{
	atf_set "descr" "Test that the command name is the name run by"
}
symlink_comm_body()
{
	ln -s ${HELPER} other-name
	atf_check -s exit:0 -o "inline:other-name\n" -e "inline:" \
		./other-name -c
}

# A file with several names: the path has the name that was used, also
# when others were looked up since.
atf_test_case hardlink_proc
hardlink_proc_head()
{
	atf_set "descr" "Test a program that has several names"
}
hardlink_proc_body()
{
	here=$(/bin/pwd)
	mkdir a b
	cp ${HELPER} a/one
	ln a/one a/two
	ln a/one b/one
	ln -s ../a/two b/link
	for i in 1 2; do
		for f in a/one a/two b/one; do
			atf_check -s exit:0 -o "inline:${here}/$f\n" $f -1
			atf_check -s exit:0 -o "inline:${here}/$f\n" $f -x
		done
		atf_check -s exit:0 -o "inline:${here}/a/two\n" b/link -1
		atf_check -s exit:0 -o "inline:link\n" b/link -c
	done
}

atf_init_test_cases()
{
	atf_add_test_case absolute_proc
	atf_add_test_case interpreter_proc
	atf_add_test_case relative_proc
	atf_add_test_case symlink_proc
	atf_add_test_case symlink_chain_proc
	atf_add_test_case symlink_dir_proc
	atf_add_test_case symlink_execname
	atf_add_test_case symlink_comm
	atf_add_test_case hardlink_proc
}
