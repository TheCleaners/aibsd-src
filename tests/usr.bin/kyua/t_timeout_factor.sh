# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause

# A test that takes twice as long as its limit allows for.
setup()
{

	export HOME="$(pwd)"
	mkdir suite
	cat > suite/slow <<EOF
#! /bin/sh
sleep 4
EOF
	chmod +x suite/slow
	cat > suite/Kyuafile <<EOF
syntax(2)
test_suite("factor")
plain_test_program{name="slow", timeout=2}
EOF
}

atf_test_case unset
unset_head()
{
	atf_set descr "Without timeout_factor a limit is what the test says"
	atf_set require.progs kyua
}
unset_body()
{

	setup
	atf_check -s exit:1 -o match:'slow:main .*broken: .*timed out' \
	    -e ignore kyua --config=none test --kyuafile=suite/Kyuafile \
	    --results-file="$(pwd)/results.db"
}

atf_test_case factor
factor_head()
{
	atf_set descr "timeout_factor multiplies the limit"
	atf_set require.progs kyua
}
factor_body()
{

	setup
	atf_check -o match:'slow:main .*passed' -e ignore \
	    kyua --config=none -v timeout_factor=5 test \
	    --kyuafile=suite/Kyuafile --results-file="$(pwd)/results.db"
}

atf_test_case invalid
invalid_head()
{
	atf_set descr "timeout_factor must be a positive integer"
	atf_set require.progs kyua
}
invalid_body()
{
	local v

	setup
	for v in 0 -1 1.5 x; do
		atf_check -s not-exit:0 -o ignore -e match:timeout_factor \
		    kyua --config=none -v timeout_factor=$v test \
		    --kyuafile=suite/Kyuafile
	done
}

atf_init_test_cases()
{

	atf_add_test_case unset
	atf_add_test_case factor
	atf_add_test_case invalid
}
