#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# With optimization the frame pointer is one more register for the program,
# as unwinding goes by the tables in .eh_frame.  Whoever walks frames, such
# as the kernel, asks for it.

setup() {
	case "$(uname -p)" in
	i386|x86_64)	;;
	*)		atf_skip "only for x86" ;;
	esac
	cat > test.c <<'EOF'
int g(int);
int f(int a) { return g(a) + a; }
EOF
}

atf_test_case omitted
omitted_head() {
	atf_set "descr" "no frame pointer at -O2"
	atf_set "require.progs" "cc"
}
omitted_body() {
	setup
	atf_check cc -O2 -S -o test.s test.c
	atf_check -s exit:1 grep -E 'mov[lq]?[[:space:]]+%[er]sp, *%[er]bp' test.s
}

atf_test_case asked_for
asked_for_head() {
	atf_set "descr" "-fno-omit-frame-pointer keeps it"
	atf_set "require.progs" "cc"
}
asked_for_body() {
	setup
	atf_check cc -O2 -fno-omit-frame-pointer -S -o test.s test.c
	atf_check -o ignore grep -E 'mov[lq]?[[:space:]]+%[er]sp, *%[er]bp' test.s
}

atf_init_test_cases() {
	atf_add_test_case omitted
	atf_add_test_case asked_for
}
