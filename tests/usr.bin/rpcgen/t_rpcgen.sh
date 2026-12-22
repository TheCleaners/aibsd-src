# $NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause

input()
{
	cat > t.x <<-'END'
	struct point {
		int x;
		int y;
	};
	END
	# A preprocessor that does nothing but copy: rpcgen passes the
	# name of the file last.
	cat > cpp <<-'END'
	#!/bin/sh
	for f; do :; done
	cat "$f"
	exit ${CPP_STATUS:-0}
	END
	chmod +x cpp
}

atf_test_case header
header_head()
{
	atf_set descr "a structure becomes a declaration"
	atf_set require.progs rpcgen
}
header_body()
{
	input
	atf_check -s exit:0 -o match:"struct point" -e empty \
	    env RPCGEN_CPP=$PWD/cpp rpcgen -h t.x
}

atf_test_case cpp_fails
cpp_fails_head()
{
	atf_set descr "a preprocessor that fails makes rpcgen fail"
	atf_set require.progs rpcgen
}
cpp_fails_body()
{
	input
	# Before any output, and after all of it.
	atf_check -s not-exit:0 -o ignore -e match:"preprocessor failed" \
	    env RPCGEN_CPP=/usr/bin/false rpcgen -h -o t.h t.x
	atf_check -s exit:1 test -e t.h
	atf_check -s not-exit:0 -o ignore -e match:"preprocessor failed" \
	    env RPCGEN_CPP=$PWD/cpp CPP_STATUS=1 rpcgen -h -o t.h t.x
	atf_check -s exit:1 test -e t.h
}

atf_init_test_cases()
{
	atf_add_test_case header
	atf_add_test_case cpp_fails
}
