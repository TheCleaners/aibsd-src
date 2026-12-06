/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Backtraces from a signal handler that interrupted a system call stub.
 *
 * The test single-steps each stub with the trap flag.  Every step
 * raises SIGTRAP, and the handler unwinds from there: through the
 * signal trampoline, the instruction the step stopped at, and the
 * callers, which must end in the same frames as the stack of
 * step_run(), the function that set the trap flag.  An instruction
 * without (or with wrong) unwind information breaks that chain.
 *
 * STUB_BACKTRACE_VERBOSE in the environment prints every step and
 * marks the ones that did not unwind.
 *
 * Only x86_64 is covered: its stubs carry unwind information.
 */

#include <sys/cdefs.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/ptrace.h>
#include <sys/shm.h>
#include <sys/syscall.h>
#include <sys/wait.h>

#include <dlfcn.h>
#include <link.h>
#include <sched.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>

#include <atf-c.h>

#ifdef __x86_64__

#define	MAXFRAMES	128

static pid_t parent;
static void *base[MAXFRAMES];
static size_t nbase;

static unsigned long steps, libc_steps, failures;
static uintptr_t libc_lo, libc_hi;
static char first_failure[256];
static bool verbose;
static unsigned long faults;
static sigjmp_buf fault_env;
static volatile bool in_unwind;

static void
fault(int sig)
{

	if (in_unwind)
		siglongjmp(fault_env, 1);
	signal(sig, SIG_DFL);
	raise(sig);
}

static bool
in_libc(uintptr_t pc)
{
	return pc >= libc_lo && pc < libc_hi;
}

struct object_lookup {
	uintptr_t pc;
	const char *name;
	uintptr_t base;
};

static int
find_object(struct dl_phdr_info *info, size_t size, void *arg)
{
	struct object_lookup *ol = arg;
	ElfW(Half) i;

	for (i = 0; i < info->dlpi_phnum; i++) {
		const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
		uintptr_t lo = info->dlpi_addr + ph->p_vaddr;

		if (ph->p_type == PT_LOAD && ol->pc >= lo &&
		    ol->pc < lo + ph->p_memsz) {
			ol->name = info->dlpi_name;
			ol->base = info->dlpi_addr;
			return 1;
		}
	}
	return 0;
}

/*
 * The unwinder's interface, declared here rather than through
 * <unwind.h>.  backtrace(3) is not used: it drops the last frame it
 * finds, taking it for the one below ___start, which would hide the
 * stub where a walk in the child of __clone must stop.
 */
struct _Unwind_Context;
typedef int (*unwind_trace_fn)(struct _Unwind_Context *, void *);
int _Unwind_Backtrace(unwind_trace_fn, void *);
uintptr_t _Unwind_GetIP(struct _Unwind_Context *);

struct walk {
	void **frames;
	size_t n, max;
};

static int
walk_frame(struct _Unwind_Context *ctx, void *arg)
{
	struct walk *w = arg;

	if (w->n == w->max)
		return 5;	/* _URC_END_OF_STACK: enough */
	w->frames[w->n++] = (void *)_Unwind_GetIP(ctx);
	return 0;
}

/* The return addresses and interrupted addresses above the caller. */
static size_t __noinline
unwind(void **frames, size_t max)
{
	struct walk w = { .frames = frames, .n = 0, .max = max };

	(void)_Unwind_Backtrace(walk_frame, &w);
	return w.n;
}

static size_t __noinline
guarded_backtrace(void **frames)
{
	volatile size_t n = 0;

	if (sigsetjmp(fault_env, 1) != 0) {
		faults++;
	} else {
		in_unwind = true;
		n = unwind(frames, MAXFRAMES);
	}
	in_unwind = false;
	return n;
}

/*
 * In the child of __clone, from the system call on, the stub is the
 * outermost frame on the child's new stack: a backtrace must stop at
 * the interrupted address, not walk past the top of that stack.
 */
static bool clone_child_checks;
static unsigned long clone_child_steps, clone_child_failures;

static void
check_clone_child(uintptr_t pc)
{
	void *frames[MAXFRAMES];
	Dl_info dli;
	size_t n;

	if (dladdr((void *)pc, &dli) == 0 ||
	    dli.dli_saddr != (void *)__clone)
		return;
	clone_child_steps++;
	n = guarded_backtrace(frames);
	if (n == 0 || (uintptr_t)frames[n - 1] != pc)
		clone_child_failures++;
	if (verbose) {
		char line[128];
		int len = snprintf(line, sizeof(line),
		    "child step %#jx: %zu frames, last %p\n",
		    (uintmax_t)pc, n, n > 0 ? frames[n - 1] : NULL);
		(void)write(STDERR_FILENO, line, (size_t)len);
	}
}

static void
handler(int sig, siginfo_t *si, void *ctx)
{
	const ucontext_t *uc = ctx;
	uintptr_t pc = (uintptr_t)_UC_MACHINE_PC(uc);
	void *frames[MAXFRAMES];
	size_t n, i, k;
	bool found_pc = false, found_tail = false;

	/* Children of fork, vfork and clone inherit the trap flag. */
	if (getpid() != parent) {
		if (clone_child_checks)
			check_clone_child(pc);
		return;
	}

	steps++;
	if (in_libc(pc))
		libc_steps++;
	if (verbose) {
		char line[256];
		Dl_info vdli;
		int len;

		memset(&vdli, 0, sizeof(vdli));
		(void)dladdr((void *)pc, &vdli);
		if (vdli.dli_fname == NULL) {
			/* dladdr() does not know ld.elf_so itself. */
			struct object_lookup ol = { .pc = pc };

			if (dl_iterate_phdr(find_object, &ol) == 1) {
				vdli.dli_fname = ol.name;
				vdli.dli_fbase = (void *)ol.base;
			}
		}
		len = snprintf(line, sizeof(line), "step %#jx %s+%#jx %s\n",
		    (uintmax_t)pc,
		    vdli.dli_fname != NULL ? vdli.dli_fname : "?",
		    (uintmax_t)(pc - (uintptr_t)vdli.dli_fbase),
		    vdli.dli_sname != NULL ? vdli.dli_sname : "?");
		(void)write(STDERR_FILENO, line, (size_t)len);
	}

	/*
	 * Wrong unwind rules send the unwinder to read arbitrary memory;
	 * a fault there counts as a failed step, not a crashed test.
	 */
	n = guarded_backtrace(frames);
	for (i = 0; i < n; i++) {
		if ((uintptr_t)frames[i] == pc) {
			found_pc = true;
			break;
		}
	}
	/*
	 * The callers of step_run() must be the ones it saw itself:
	 * base[2] onwards (base[0] is in unwind(), base[1] in step_run()).
	 */
	if (found_pc && n >= nbase - 2) {
		k = n - (nbase - 2);
		found_tail = k > i &&
		    memcmp(&frames[k], &base[2],
			(nbase - 2) * sizeof(base[0])) == 0;
	}
	if (found_pc && found_tail)
		return;

	if (verbose) {
		char line[64];
		int len = snprintf(line, sizeof(line), "  FAIL %zu frames\n", n);
		(void)write(STDERR_FILENO, line, (size_t)len);
	}
	if (failures++ == 0) {
		Dl_info dli;
		const char *sym = "?";
		uintptr_t off = 0;

		if (dladdr((void *)pc, &dli) != 0 && dli.dli_sname != NULL) {
			sym = dli.dli_sname;
			off = pc - (uintptr_t)dli.dli_saddr;
		}
		snprintf(first_failure, sizeof(first_failure),
		    "pc %#jx (%s+%#jx, %s), %zu frames, pc %sfound, "
		    "callers %smatched",
		    (uintmax_t)pc, sym, (uintmax_t)off,
		    in_libc(pc) ? "libc" : "not libc", n,
		    found_pc ? "" : "not ", found_tail ? "" : "not ");
	}
}

static int
find_libc(struct dl_phdr_info *info, size_t size, void *arg)
{
	const uintptr_t pc = (uintptr_t)arg;
	ElfW(Half) i;

	for (i = 0; i < info->dlpi_phnum; i++) {
		const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
		uintptr_t lo = info->dlpi_addr + ph->p_vaddr;
		uintptr_t hi = lo + ph->p_memsz;

		if (ph->p_type == PT_LOAD && (ph->p_flags & PF_X) != 0 &&
		    pc >= lo && pc < hi) {
			libc_lo = lo;
			libc_hi = hi;
			return 1;
		}
	}
	return 0;
}

static void
setup(void)
{
	struct sigaction sa;

	parent = getpid();
	verbose = getenv("STUB_BACKTRACE_VERBOSE") != NULL;

	/* libc's text: the executable segment that holds getpid(). */
	ATF_REQUIRE(dl_iterate_phdr(find_libc, (void *)&getpid) == 1);

	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = handler;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	ATF_REQUIRE(sigaction(SIGTRAP, &sa, NULL) == 0);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = fault;
	sa.sa_flags = SA_NODEFER;
	sigemptyset(&sa.sa_mask);
	ATF_REQUIRE(sigaction(SIGSEGV, &sa, NULL) == 0);
	ATF_REQUIRE(sigaction(SIGBUS, &sa, NULL) == 0);
}

/*
 * Set and clear the trap flag.  They are assembly functions with their
 * own unwind information, because pushfq and popfq move the stack
 * pointer behind the compiler's back: done inline, a step between them
 * would unwind with the wrong frame size.
 */
void trap_flag_set(void);
void trap_flag_clear(void);
__asm(
"	.text\n"
"	.p2align 4\n"
"	.type	trap_flag_set,@function\n"
"trap_flag_set:\n"
"	.cfi_startproc\n"
"	pushfq\n"
"	.cfi_adjust_cfa_offset 8\n"
"	orq	$0x100,(%rsp)\n"
"	popfq\n"
"	.cfi_adjust_cfa_offset -8\n"
"	ret\n"
"	.cfi_endproc\n"
"	.size	trap_flag_set, .-trap_flag_set\n"
"	.p2align 4\n"
"	.type	trap_flag_clear,@function\n"
"trap_flag_clear:\n"
"	.cfi_startproc\n"
"	pushfq\n"
"	.cfi_adjust_cfa_offset 8\n"
"	andq	$~0x100,(%rsp)\n"
"	popfq\n"
"	.cfi_adjust_cfa_offset -8\n"
"	ret\n"
"	.cfi_endproc\n"
"	.size	trap_flag_clear, .-trap_flag_clear\n"
);

static void __noinline
step_run(void (*fn)(void))
{

	nbase = unwind(base, MAXFRAMES);
	ATF_REQUIRE(nbase >= 3);

	trap_flag_set();
	(*fn)();
	trap_flag_clear();
}

static void
check(void (*fn)(void))
{

	/*
	 * LLVM libunwind applies the unwind rules in force *before* the
	 * address it looks up, and does so for the frame a signal
	 * interrupted as well (parseFDEInstructions() stops while the
	 * location is below the address, codeOffset < pcoffset).  That is
	 * right for a return address, but for an interrupted instruction
	 * the rule starting at that very address applies: the one right
	 * after a push, a pop or a frame setup.  libgcc includes it for
	 * signal frames.  Every function that sets up a frame, the test's
	 * own included, has such instructions, so each case fails until
	 * libunwind is fixed.
	 */
	atf_tc_expect_fail("libunwind ignores the unwind rule at the "
	    "address of a signal-interrupted instruction");

	setup();
	/*
	 * Run once untraced, so that lazy binding has resolved the PLT
	 * slots: stepping would otherwise go through ld.elf_so's
	 * _rtld_bind_start, which has no unwind information.
	 */
	(*fn)();
	step_run(fn);
	printf("%lu steps, %lu in libc, %lu failures (%lu faults in the "
	    "unwinder)\n", steps, libc_steps, failures, faults);
	ATF_CHECK_MSG(failures == 0, "%lu of %lu steps did not unwind; "
	    "first: %s", failures, steps, first_failure);
	ATF_CHECK_MSG(libc_steps > 0, "no step in libc");
}

#define	STUB_TC(name, descr)						\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", descr);				\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	check(do_##name);						\
}

static void
do_pipe(void)
{
	int fds[2];

	if (pipe(fds) == 0) {
		close(fds[0]);
		close(fds[1]);
	}
}
STUB_TC(pipe, "Unwind from every instruction of pipe(2)")

static void
do_fork(void)
{
	pid_t pid;
	int status;

	pid = fork();
	if (pid == 0)
		_exit(0);
	if (pid > 0)
		(void)waitpid(pid, &status, 0);
}
STUB_TC(fork, "Unwind from every instruction of fork(2)")

static void
do_vfork(void)
{
	pid_t pid;
	int status;

	pid = vfork();
	if (pid == 0)
		_exit(0);
	if (pid > 0)
		(void)waitpid(pid, &status, 0);
}
STUB_TC(vfork, "Unwind from every instruction of vfork(2)")

/*
 * The child's stack, with a plausible return address planted just above
 * its top: a rule that still describes the parent's frame there would
 * make the walk continue into clone_child() instead of stopping.
 */
static struct {
	char stack[64 * 1024];
	void *above[8];
} clone_area __aligned(16);

static int clone_status;

static int
clone_child(void *arg)
{

	/* Steps in __clone before this function: all must have stopped. */
	if (!clone_child_checks)
		return 0;
	if (clone_child_steps == 0)
		return 100;
	return clone_child_failures > 99 ? 99 : (int)clone_child_failures;
}

static void
do_clone(void)
{
	pid_t pid;
	int status;

	for (size_t i = 0; i < __arraycount(clone_area.above); i++)
		clone_area.above[i] = (void *)((uintptr_t)clone_child + 1);
	pid = __clone(clone_child, clone_area.stack + sizeof(clone_area.stack),
	    SIGCHLD, NULL);
	if (pid > 0 && waitpid(pid, &status, 0) == pid)
		clone_status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
	else
		clone_status = -2;
	/* The error path of __clone. */
	(void)__clone(NULL, NULL, SIGCHLD, NULL);
}
STUB_TC(clone, "Unwind from every instruction of clone(2) in the parent")

ATF_TC(clone_child);
ATF_TC_HEAD(clone_child, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Unwind from __clone in the child: the walk stops at the stub");
}
ATF_TC_BODY(clone_child, tc)
{

	clone_child_checks = true;
	check(do_clone);
	ATF_CHECK_MSG(clone_status == 0, "child: status %d (failed steps, "
	    "or 100 for no step checked)", clone_status);
}

static void
do_getcontext(void)
{
	ucontext_t uc;

	(void)getcontext(&uc);
}
STUB_TC(getcontext, "Unwind from every instruction of getcontext(2)")

static void
do_swapcontext(void)
{
	ucontext_t uc;
	ucontext_t *volatile ucp = &uc;

	/*
	 * Saves the context, then resumes it: swapcontext() returns 0
	 * once.  (ucp hides the aliasing from the compiler.)
	 */
	(void)swapcontext(&uc, ucp);
}
STUB_TC(swapcontext, "Unwind from every instruction of swapcontext(3)")

static void
do_ptrace(void)
{

	/* Fails with EINVAL: the path through __cerror. */
	(void)ptrace(PT_ATTACH, getpid(), NULL, 0);
}
STUB_TC(ptrace, "Unwind from every instruction of ptrace(2) and __cerror")

static void
do_brk(void)
{
	void *cur;

	cur = sbrk(0);
	if (cur != (void *)-1)
		(void)brk(cur);
}
STUB_TC(brk, "Unwind from every instruction of sbrk(2) and brk(2)")

static void
do_syscall(void)
{

	(void)syscall(SYS_getpid);
	(void)__syscall(SYS_getpid);
	/* Fails with EINVAL. */
	(void)shmat(-1, NULL, 0);
}
STUB_TC(syscall, "Unwind from every instruction of syscall(2), "
    "__syscall(2) and shmat(2)")

#endif /* __x86_64__ */

ATF_TC(other_ports);
ATF_TC_HEAD(other_ports, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Placeholder for ports whose stubs have no unwind information");
}
ATF_TC_BODY(other_ports, tc)
{
#ifdef __x86_64__
	atf_tc_skip("covered by the x86_64 cases");
#else
	atf_tc_skip("system call stubs have no unwind information here");
#endif
}

ATF_TP_ADD_TCS(tp)
{
#ifdef __x86_64__
	ATF_TP_ADD_TC(tp, pipe);
	ATF_TP_ADD_TC(tp, fork);
	ATF_TP_ADD_TC(tp, vfork);
	ATF_TP_ADD_TC(tp, clone);
	ATF_TP_ADD_TC(tp, clone_child);
	ATF_TP_ADD_TC(tp, getcontext);
	ATF_TP_ADD_TC(tp, swapcontext);
	ATF_TP_ADD_TC(tp, ptrace);
	ATF_TP_ADD_TC(tp, brk);
	ATF_TP_ADD_TC(tp, syscall);
#endif
	ATF_TP_ADD_TC(tp, other_ports);

	return atf_no_error();
}
