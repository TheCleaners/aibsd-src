# $NetBSD: t_ifunc_static.sh,v 1.4 2022/06/22 21:11:41 wiz Exp $
#
# Copyright (c) 2018 The NetBSD Foundation, Inc.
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

check()
{
	atf_check -s exit:0 env USE_IFUNC2=0 "$(atf_get_srcdir)/$1" 3735928559
	atf_check -s exit:1 env USE_IFUNC2=0 "$(atf_get_srcdir)/$1" 3203391149
	atf_check -s exit:1 env USE_IFUNC2=1 "$(atf_get_srcdir)/$1" 3735928559
	atf_check -s exit:0 env USE_IFUNC2=1 "$(atf_get_srcdir)/$1" 3203391149
}

atf_test_case ifunc_static
ifunc_static_head()
{
	atf_set "descr" "Checks support for ifunc relocations in static binaries"
}
ifunc_static_body()
{
	case `uname -p` in
	i386|x86_64|powerpc|*sparc*|*arm*|*aarch64*)
		;;
	*)
		atf_skip "ifunc is only supported on AARCH64, ARM, i386, PowerPC, SPARC and x86-64"
		;;
	esac

	check h_ifunc_static
}

atf_test_case ifunc_stapie
ifunc_stapie_head()
{
	atf_set "descr" "Checks support for ifunc relocations in static" \
	    "position-independent binaries"
}
ifunc_stapie_body()
{
	case `uname -p` in
	i386|x86_64)
		;;
	*)
		atf_skip "static PIE is only supported on i386 and x86-64"
		;;
	esac

	check h_ifunc_stapie
}

atf_init_test_cases()
{
	atf_add_test_case ifunc_static
	atf_add_test_case ifunc_stapie
}
