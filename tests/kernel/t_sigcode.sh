#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# Signal handlers set with the interface of NetBSD 1.6, whose return goes
# through a trampoline that the kernel maps into the program.

run()
{
	cat > prog.c <<-'END'
	#include <sys/syscall.h>
	#include <signal.h>
	#include <stdio.h>
	#include <string.h>
	#include <unistd.h>

	static volatile sig_atomic_t caught;

	static void
	handler(int sig)
	{
		caught++;
	}

	int
	main(void)
	{
		struct sigaction sa;

		memset(&sa, 0, sizeof(sa));
		sa.sa_handler = handler;
		/* The interface of NetBSD 1.6: the kernel has the trampoline. */
		if (syscall(SYS_compat_16___sigaction14, SIGUSR1, &sa, NULL) == -1) {
			perror("sigaction14");
			return 2;
		}
		kill(getpid(), SIGUSR1);
		kill(getpid(), SIGUSR1);
		printf("caught %d\n", (int)caught);
		return 0;
	}
	END
	atf_check -o ignore -e ignore cc "$@" -o prog prog.c
	# Without the module there is no trampoline.
	modload compat_16 >/dev/null 2>&1
	modload compat_netbsd32_16 >/dev/null 2>&1
	./prog >out 2>err
	if [ $? -eq 2 ]; then
		atf_skip "$(cat err)"
	fi
	atf_check -o inline:"caught 2\n" ./prog
}

atf_test_case native
native_head()
{
	atf_set descr "return from a handler through the kernel's trampoline"
	atf_set require.progs "cc"
	atf_set require.user "root"
}
native_body()
{
	case $(uname -p) in
	x86_64|aarch64*|riscv*)
		atf_skip "this port never had the old interface"
		;;
	esac
	run
}

atf_test_case netbsd32
netbsd32_head()
{
	atf_set descr "the same in a 32-bit program on a 64-bit kernel"
	atf_set require.progs "cc"
	atf_set require.user "root"
}
netbsd32_body()
{
	if ! cc -dM -E - < /dev/null | grep -q _LP64; then
		atf_skip "not a 64-bit system"
	fi
	if ! cc -m32 -dM -E - < /dev/null > def32 2> /dev/null ||
	    grep -q _LP64 def32; then
		atf_skip "cc -m32 not supported"
	fi
	run -m32
}

atf_init_test_cases()
{
	atf_add_test_case native
	atf_add_test_case netbsd32
}
