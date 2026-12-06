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
 * raises SIGTRAP, and the handler unwinds from the interrupted context:
 * the instruction the step stopped at, then the callers, which must end
 * in the same frames as the stack of step_run(), the function that set
 * the trap flag.  An instruction without (or with wrong) unwind
 * information breaks that chain.
 *
 * The walk starts from the interrupted registers with libunwind's
 * cursor interface rather than through the signal trampoline.  For an
 * interrupted instruction the unwind rule that starts at its address
 * applies (libgcc: the return address plus one for a signal frame);
 * LLVM libunwind applies the one before it.  Starting at pc + 1, as a
 * plain frame, makes libunwind apply the right rule, so a failed step
 * here is a fault in the unwind information, not in libunwind.  The
 * case through_sigtramp walks the normal way, through the trampoline,
 * and is an expected failure until libunwind is fixed.
 *
 * Steps in libc and in this program are checked; steps elsewhere (the
 * dynamic linker, whose own copies of some assembly have no unwind
 * information yet) are counted only.
 *
 * ld.elf_so blocks every signal but SIGTRAP while it holds its exclusive
 * lock, so a step inside that region would run the handler, whose
 * dladdr() and dl_iterate_phdr() (its own and the unwinder's) take the
 * lock again and abort with "dead lock detected".  No case steps there:
 * lazy binding is avoided (-z now and an untraced first run), and fork's
 * __locked_fork takes the lock shared.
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

#include <libunwind.h>
#include <unwind.h>

#define	MAXFRAMES	128

struct range {
	uintptr_t lo, hi;
};

static pid_t parent;
static void *base[MAXFRAMES];
static size_t nbase;

static unsigned long steps, libc_steps, prog_steps, other_steps;
static unsigned long failures, faults, ret_steps;
static struct range libc_text, prog_text;
static char first_failure[256];
static bool verbose;
static sigjmp_buf fault_env;
static volatile bool in_unwind;

/* __clone, found without a PLT slot of this program's (L2).  */
static uintptr_t clone_addr;

/* Steps of the parent in __clone's region without a return address.  */
static uintptr_t prev_pc;
static unsigned clone_region, clone_region_steps;

/* The child of __clone.  */
static bool clone_child_checks;
static unsigned long clone_child_steps, clone_child_failures;

/* The exit status of the last child: -1 none, -2 killed or lost.  */
static int child_status = -1;

/* The through_sigtramp case: only steps in cfi_rows() count.  */
static bool sigtramp_walk;
static unsigned long rows_steps;

static void
fault(int sig)
{

	if (in_unwind)
		siglongjmp(fault_env, 1);
	signal(sig, SIG_DFL);
	raise(sig);
}

static bool
in_range(const struct range *r, uintptr_t pc)
{
	return pc >= r->lo && pc < r->hi;
}

struct object_lookup {
	uintptr_t pc;
	const char *name;
	uintptr_t base;
	struct range text;
};

/* The object and executable segment holding ol->pc.  */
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
			ol->text.lo = lo;
			ol->text.hi = lo + ph->p_memsz;
			return 1;
		}
	}
	return 0;
}

static void
text_of(uintptr_t pc, struct range *r)
{
	struct object_lookup ol = { .pc = pc };

	ATF_REQUIRE(dl_iterate_phdr(find_object, &ol) == 1);
	*r = ol.text;
}

/*
 * The walk the normal way: _Unwind_Backtrace from here, through the
 * signal trampoline if called from a handler.  (Not backtrace(3): it
 * drops the last frame it finds, taking it for the one below ___start.)
 */
struct walk {
	void **frames;
	size_t n, max;
};

static _Unwind_Reason_Code
walk_frame(struct _Unwind_Context *ctx, void *arg)
{
	struct walk *w = arg;

	if (w->n == w->max)
		return _URC_END_OF_STACK;	/* enough */
	w->frames[w->n++] = (void *)_Unwind_GetIP(ctx);
	return _URC_NO_REASON;
}

/* The return addresses and interrupted addresses above the caller. */
static size_t __noinline
unwind(void **frames, size_t max)
{
	struct walk w = { .frames = frames, .n = 0, .max = max };

	(void)_Unwind_Backtrace(walk_frame, &w);
	return w.n;
}

/*
 * The walk from an interrupted context: frames[0] is the interrupted
 * pc, then the callers.  Returns 0 if pc has no unwind information.
 */
static size_t
unwind_context(const ucontext_t *uc, void **frames, size_t max)
{
	static const struct {
		int unw, mc;
	} regs[] = {
		{ UNW_X86_64_RAX, _REG_RAX }, { UNW_X86_64_RDX, _REG_RDX },
		{ UNW_X86_64_RCX, _REG_RCX }, { UNW_X86_64_RBX, _REG_RBX },
		{ UNW_X86_64_RSI, _REG_RSI }, { UNW_X86_64_RDI, _REG_RDI },
		{ UNW_X86_64_RBP, _REG_RBP }, { UNW_X86_64_RSP, _REG_RSP },
		{ UNW_X86_64_R8, _REG_R8 }, { UNW_X86_64_R9, _REG_R9 },
		{ UNW_X86_64_R10, _REG_R10 }, { UNW_X86_64_R11, _REG_R11 },
		{ UNW_X86_64_R12, _REG_R12 }, { UNW_X86_64_R13, _REG_R13 },
		{ UNW_X86_64_R14, _REG_R14 }, { UNW_X86_64_R15, _REG_R15 },
	};
	const __greg_t *g = uc->uc_mcontext.__gregs;
	const uintptr_t pc = g[_REG_RIP];
	unw_context_t uctx;
	unw_cursor_t cur;
	unw_proc_info_t pi;
	unw_word_t ip;
	size_t i, n = 0;

	if (unw_getcontext(&uctx) != 0 || unw_init_local(&cur, &uctx) != 0)
		return 0;
	for (i = 0; i < __arraycount(regs); i++) {
		if (unw_set_reg(&cur, regs[i].unw,
			(unw_word_t)g[regs[i].mc]) != 0)
			return 0;
	}
	if (unw_set_reg(&cur, UNW_REG_IP, pc) != 0 ||
	    unw_get_proc_info(&cur, &pi) != 0)
		return 0;
	frames[n++] = (void *)pc;
	if (pc + 1 < pi.end_ip) {
		/* The rule at pc applies, the next instruction's does not. */
		if (unw_set_reg(&cur, UNW_REG_IP, pc + 1) != 0)
			return n;
	} else if (*(const uint8_t *)pc == 0xc3) {
		/*
		 * A one-byte ret that ends its function: pc + 1 is past it.
		 * Any correct rule there says the return address is on top
		 * of the stack; continue from the caller.
		 */
		const uintptr_t sp = g[_REG_RSP];

		if (unw_set_reg(&cur, UNW_REG_SP, sp + 8) != 0 ||
		    unw_set_reg(&cur, UNW_REG_IP,
			*(const uintptr_t *)sp) != 0)
			return n;
		frames[n++] = *(void *const *)sp;
		ret_steps++;
	} else {
		return n;
	}
	while (n < max && unw_step(&cur) > 0) {
		if (unw_get_reg(&cur, UNW_REG_IP, &ip) != 0)
			break;
		frames[n++] = (void *)ip;
	}
	return n;
}

/*
 * Wrong unwind rules send the unwinder to read arbitrary memory; a fault
 * there counts as a failed step, not a crashed test.
 */
static size_t __noinline
guarded_walk(const ucontext_t *uc, void **frames)
{
	volatile size_t n = 0;

	if (sigsetjmp(fault_env, 1) != 0) {
		faults++;
	} else {
		in_unwind = true;
		n = uc != NULL ? unwind_context(uc, frames, MAXFRAMES) :
		    unwind(frames, MAXFRAMES);
	}
	in_unwind = false;
	return n;
}

static void
say(const char *line, int len)
{

	if (len > 0)
		(void)write(STDERR_FILENO, line, (size_t)len);
}

/*
 * In the child of __clone, from the system call on, the stub is the
 * outermost frame on the child's new stack: the walk must stop at the
 * interrupted address, not walk past the top of that stack.
 */
static void
check_clone_child(const ucontext_t *uc, uintptr_t pc)
{
	void *frames[MAXFRAMES];
	Dl_info dli;
	size_t n;

	if (dladdr((void *)pc, &dli) == 0 ||
	    (uintptr_t)dli.dli_saddr != clone_addr)
		return;
	clone_child_steps++;
	n = guarded_walk(uc, frames);
	if (n != 1 || (uintptr_t)frames[0] != pc)
		clone_child_failures++;
	if (verbose) {
		char line[128];

		say(line, snprintf(line, sizeof(line),
		    "child step %#jx: %zu frames, last %p\n",
		    (uintmax_t)pc, n, n > 0 ? frames[n - 1] : NULL));
	}
}

/*
 * Do frames[] start at pc and end in step_run()'s callers, with at least
 * pc before them?  (step_run() itself is not required: it reaches
 * trap_flag_clear() with a tail jump.)
 */
static bool
reaches_callers(void *const *frames, size_t n, uintptr_t pc)
{
	size_t k;

	/* base[0] is in unwind(), base[1] in step_run(): skip both. */
	if (n < nbase - 1 || (uintptr_t)frames[0] != pc)
		return false;
	k = n - (nbase - 2);
	return memcmp(&frames[k], &base[2],
	    (nbase - 2) * sizeof(base[0])) == 0;
}

static void
handler(int sig, siginfo_t *si, void *ctx)
{
	const ucontext_t *uc = ctx;
	uintptr_t pc = (uintptr_t)_UC_MACHINE_PC(uc);
	void *frames[MAXFRAMES];
	const char *how;
	bool ok, region = false;
	size_t n;

	/* Children of fork, vfork and clone inherit the trap flag. */
	if (getpid() != parent) {
		if (clone_child_checks)
			check_clone_child(uc, pc);
		return;
	}

	/*
	 * In __clone the three instructions after the system call (jc,
	 * cmpl, jne) have no return address, for the child's sake: the
	 * parent's walk must stop there too.
	 */
	if (prev_pc != 0 && *(const uint16_t *)prev_pc == 0x050f) {
		Dl_info dli;					/* syscall */

		if (dladdr((void *)prev_pc, &dli) != 0 &&
		    (uintptr_t)dli.dli_saddr == clone_addr)
			clone_region = 3;
	}
	prev_pc = pc;
	if (clone_region > 0) {
		clone_region--;
		clone_region_steps++;
		region = true;
	}

	steps++;
	if (in_range(&libc_text, pc))
		libc_steps++;
	else if (in_range(&prog_text, pc))
		prog_steps++;
	else {
		other_steps++;
		if (!sigtramp_walk)
			return;
	}
	if (verbose) {
		char line[256];
		Dl_info vdli;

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
		say(line, snprintf(line, sizeof(line), "step %#jx %s+%#jx %s\n",
		    (uintmax_t)pc,
		    vdli.dli_fname != NULL ? vdli.dli_fname : "?",
		    (uintmax_t)(pc - (uintptr_t)vdli.dli_fbase),
		    vdli.dli_sname != NULL ? vdli.dli_sname : "?"));
	}

	if (sigtramp_walk) {
		/* Only cfi_rows()'s steps; frames[0] is in this handler. */
		extern char cfi_rows[], cfi_rows_end[];
		size_t i;

		if (pc < (uintptr_t)cfi_rows || pc >= (uintptr_t)cfi_rows_end)
			return;
		rows_steps++;
		n = guarded_walk(NULL, frames);
		for (i = 0; i < n && (uintptr_t)frames[i] != pc; i++)
			continue;
		ok = i < n && reaches_callers(&frames[i], n - i, pc);
		how = "through the trampoline";
	} else if (region) {
		n = guarded_walk(uc, frames);
		ok = n == 1 && (uintptr_t)frames[0] == pc;
		how = "must stop at pc";
	} else {
		n = guarded_walk(uc, frames);
		ok = reaches_callers(frames, n, pc);
		how = "must reach step_run's callers";
	}
	if (ok)
		return;

	if (verbose) {
		char line[64];

		say(line, snprintf(line, sizeof(line), "  FAIL %zu frames\n",
		    n));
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
		    "pc %#jx (%s+%#jx, %s), %zu frames, %s",
		    (uintmax_t)pc, sym, (uintmax_t)off,
		    in_range(&libc_text, pc) ? "libc" : "not libc", n, how);
	}
}

static void
setup(void)
{
	struct sigaction sa;
	void *getpid_addr;

	parent = getpid();
	verbose = getenv("STUB_BACKTRACE_VERBOSE") != NULL;

	/*
	 * libc's text: the executable segment holding getpid().  Both
	 * addresses come from dlsym(), not from this program's references,
	 * which could resolve to a PLT slot or a copy.
	 */
	getpid_addr = dlsym(RTLD_DEFAULT, "getpid");
	ATF_REQUIRE(getpid_addr != NULL);
	text_of((uintptr_t)getpid_addr, &libc_text);
	clone_addr = (uintptr_t)dlsym(RTLD_DEFAULT, "__clone");
	ATF_REQUIRE(clone_addr != 0);
	ATF_REQUIRE(in_range(&libc_text, clone_addr));
	text_of((uintptr_t)&setup, &prog_text);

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
 *
 * cfi_rows() has a rule starting at each instruction after the first,
 * for the through_sigtramp case.  It pushes a zero: the rule before
 * addq takes that for the return address, so the wrong rule ends the
 * walk there instead of finding the callers by chance.
 */
void trap_flag_set(void);
void trap_flag_clear(void);
void cfi_rows_fn(void);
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
"	.p2align 4\n"
"	.type	cfi_rows_fn,@function\n"
"cfi_rows_fn:\n"
"cfi_rows:\n"
"	.cfi_startproc\n"
"	pushq	$0\n"
"	.cfi_adjust_cfa_offset 8\n"
"	addq	$8,%rsp\n"
"	.cfi_adjust_cfa_offset -8\n"
"	ret\n"
"	.cfi_endproc\n"
"cfi_rows_end:\n"
"	.size	cfi_rows_fn, .-cfi_rows_fn\n"
);

static void __noinline
step_run(void (*fn)(void))
{

	nbase = unwind(base, MAXFRAMES);
	ATF_REQUIRE(nbase >= 3);

	prev_pc = 0;
	trap_flag_set();
	(*fn)();
	trap_flag_clear();
}

static void
run(void (*fn)(void))
{

	setup();
	/*
	 * Run once untraced, so that lazy binding has resolved the PLT
	 * slots: stepping would otherwise go through ld.elf_so's
	 * _rtld_bind_start, which has no unwind information.
	 */
	(*fn)();
	child_status = -1;
	step_run(fn);
	printf("%lu steps: %lu in libc, %lu in the program, %lu elsewhere "
	    "(not checked); %lu at a ret ending its function; %lu failures "
	    "(%lu faults in the unwinder)\n", steps, libc_steps, prog_steps,
	    other_steps, ret_steps, failures, faults);
}

static void
check(void (*fn)(void))
{

	run(fn);
	ATF_REQUIRE_MSG(steps > 0, "no step was taken");
	ATF_REQUIRE_MSG(libc_steps > 0, "no step in libc");
	ATF_CHECK_MSG(failures == 0, "%lu of %lu steps did not unwind; "
	    "first: %s", failures, steps, first_failure);
}

/* For the cases with a child: it must have exited with status 0.  */
static void
check_child(void)
{

	ATF_CHECK_MSG(child_status == 0, "child: status %d (-1 none, "
	    "-2 killed or not waited for)", child_status);
}

static void
wait_child(pid_t pid)
{
	int status;

	if (pid > 0 && waitpid(pid, &status, 0) == pid &&
	    WIFEXITED(status))
		child_status = WEXITSTATUS(status);
	else
		child_status = -2;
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

#define	STUB_CHILD_TC(name, descr)					\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", descr);				\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	check(do_##name);						\
	check_child();							\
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

	pid = fork();
	if (pid == 0)
		_exit(0);
	wait_child(pid);
}
STUB_CHILD_TC(fork, "Unwind from every instruction of fork(2)")

static void
do_vfork(void)
{
	pid_t pid;

	pid = vfork();
	if (pid == 0)
		_exit(0);
	wait_child(pid);
}
STUB_CHILD_TC(vfork, "Unwind from every instruction of vfork(2)")

/*
 * The child's stack, with a plausible return address planted just above
 * its top: a rule that still describes the parent's frame there would
 * make the walk continue into clone_child() instead of stopping.
 */
static struct {
	char stack[64 * 1024];
	void *above[8];
} clone_area __aligned(16);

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
	int (*clonep)(int (*)(void *), void *, int, void *) =
	    (void *)clone_addr;
	pid_t pid;

	for (size_t i = 0; i < __arraycount(clone_area.above); i++)
		clone_area.above[i] = (void *)((uintptr_t)clone_child + 1);
	pid = (*clonep)(clone_child,
	    clone_area.stack + sizeof(clone_area.stack), SIGCHLD, NULL);
	wait_child(pid);
	/* The error path of __clone. */
	(void)(*clonep)(NULL, NULL, SIGCHLD, NULL);
}

ATF_TC(clone);
ATF_TC_HEAD(clone, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Unwind from every instruction of clone(2) in the parent");
}
ATF_TC_BODY(clone, tc)
{

	check(do_clone);
	ATF_CHECK_MSG(clone_region_steps == 3, "%u steps in __clone's "
	    "region without a return address, expected 3",
	    clone_region_steps);
	check_child();
}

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
	ATF_REQUIRE_MSG(child_status >= 0 && child_status <= 100,
	    "child: status %d (killed or not waited for)", child_status);
	ATF_REQUIRE_MSG(child_status != 100, "child: no step in __clone");
	ATF_CHECK_MSG(child_status == 0, "child: %d steps in __clone did "
	    "not stop at the stub", child_status);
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

static void
do_cfi_rows(void)
{

	cfi_rows_fn();
}

ATF_TC(through_sigtramp);
ATF_TC_HEAD(through_sigtramp, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Unwind through the signal trampoline from instructions where "
	    "an unwind rule starts");
}
ATF_TC_BODY(through_sigtramp, tc)
{

	sigtramp_walk = true;
	run(do_cfi_rows);
	ATF_REQUIRE_MSG(rows_steps == 3, "%lu steps in cfi_rows, expected 3",
	    rows_steps);
	/*
	 * LLVM libunwind applies the rule in force before the address of
	 * the frame a signal interrupted (parseFDEInstructions(),
	 * codeOffset < pcoffset), not the one starting there, as libgcc
	 * does: the steps at addq and ret unwind with the wrong frame
	 * size.  Passes once libunwind is fixed; then drop the marker.
	 */
	atf_tc_expect_fail("libunwind ignores the unwind rule at the "
	    "address of a signal-interrupted instruction");
	ATF_CHECK_MSG(failures == 0, "%lu of %lu steps did not unwind; "
	    "first: %s", failures, rows_steps, first_failure);
}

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
	ATF_TP_ADD_TC(tp, through_sigtramp);
#endif
	ATF_TP_ADD_TC(tp, other_ports);

	return atf_no_error();
}
