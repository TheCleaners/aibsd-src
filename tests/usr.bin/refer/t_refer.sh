# $NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case same_reference
same_reference_head()
{
	atf_set descr "a reference given twice is listed once"
	atf_set require.progs refer
}
same_reference_body()
{
	cat >in <<'EOF'
First.
.[
%A Ann Author
%T One Title
%D 1999
.]
Second.
.[
%A Bob Writer
%T Another Title
%D 2001
.]
Third.
.[
%A Ann Author
%T One Title
%D 1999
.]
.[
$LIST$
.]
EOF
	atf_check -o save:out refer -n -e in
	atf_check -o inline:'1\n' grep -c 'One Title' out
	atf_check -o inline:'1\n' grep -c 'Another Title' out
}

atf_init_test_cases()
{
	atf_add_test_case same_reference
}
