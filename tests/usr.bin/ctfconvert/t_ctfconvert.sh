# $NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors.
#
# SPDX-License-Identifier: BSD-2-Clause
#

# DW_FORM_strx2 is a two-byte index.  Read as one byte, every later
# attribute of the entry is taken from the wrong place: the variable
# loses its type, or the conversion fails or crashes.
#
# The variable's name is the last entry of the string offsets table.
# Where relocations carry their addend (amd64, aarch64), a reader that
# skips a relocation ending at the end of its section takes the
# table's first string for it.
atf_test_case strx2
strx2_head()
{
	atf_set "descr" "ctfconvert reads DWARF 5 two-byte string indexes"
	atf_set "require.progs" "cc ctfconvert ctfdump"
}
strx2_body()
{
	atf_check cc -c -o h_strx2.o "$(atf_get_srcdir)/h_strx2.S"
	atf_check ctfconvert -g -L VERSION h_strx2.o
	atf_check -o match:'\[0\] 1 +strx2_var' \
	    -o match:'int encoding=SIGNED offset=0 bits=32' \
	    ctfdump -d -t h_strx2.o
}

# GCC gives the constructors it adds for -fsanitize=thread an
# unspecified return type (DW_TAG_unspecified_type).  CTF has no such
# kind; a converter that knows no better leaves the function without a
# type and fails the whole file, and with it a kernel built with the
# concurrency sanitizer.
atf_test_case unspecified
unspecified_head()
{
	atf_set "descr" "ctfconvert reads an unspecified type as void"
	atf_set "require.progs" "cc ctfconvert ctfdump"
}
unspecified_body()
{
	atf_check cc -c -o h_unspec.o "$(atf_get_srcdir)/h_unspec.S"
	atf_check ctfconvert -g -L VERSION h_unspec.o
	atf_check -o match:'<1> void ' ctfdump -t h_unspec.o
	atf_check -o match:'unspec_fn \(.*\) returns: 1 args: \(\)' \
	    ctfdump -f h_unspec.o
}

atf_init_test_cases()
{
	atf_add_test_case strx2
	atf_add_test_case unspecified
}
