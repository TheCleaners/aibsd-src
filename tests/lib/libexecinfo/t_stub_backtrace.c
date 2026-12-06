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
 * Each walk must also recover the callee-saved registers: at run()'s
 * frame as step_run() saw them, and at the frame of every call in
 * progress as the callee found them at its first instruction.  Steps
 * outside the test's scaffolding need the function under test among
 * the frames.  At a one-byte ret that ends its function, where pc + 1
 * is past the function, the rule is read from the FDE instead (CFA
 * %rsp + 8, return address at CFA - 8), and the walk continues from the
 * return address.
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

/*
 * The callee-saved registers whose rules are checked: their values at
 * run()'s frame must come out of every walk as step_run() saw them, and
 * at the frame of every call in progress as the callee found them on
 * entry (struct call).  DWARF numbers, which libunwind's UNW_X86_64_*
 * follow.
 */
static const int saved_regs[] = {
	UNW_X86_64_RBX, UNW_X86_64_RBP, UNW_X86_64_R12, UNW_X86_64_R13,
	UNW_X86_64_R14, UNW_X86_64_R15,
};
#define	NSAVED	__arraycount(saved_regs)

struct walk {
	void *frames[MAXFRAMES];
	unw_word_t regs[MAXFRAMES][NSAVED];	/* from unwind_context */
	unw_word_t sp[MAXFRAMES];		/* likewise */
	size_t n;
	bool stopped;	/* the last step found no return address */
	bool bad_ret;	/* pc is a ret ending its function, with a wrong rule */
};

/*
 * Calls in progress, as seen at the first instruction of the callee:
 * the return address, the stack pointer after the return, and the
 * caller's callee-saved registers, which a walk must recover for that
 * frame for as long as the call lasts.
 */
struct call {
	unw_word_t ra, sp;
	unw_word_t regs[NSAVED];
};
static struct call calls[64];
static size_t ncalls;

static pid_t parent;
static void *base[MAXFRAMES];
static unw_word_t base_regs[NSAVED];	/* at base[2], run()'s frame */
static size_t nbase;

static unsigned long steps, libc_steps, prog_steps, other_steps;
static unsigned long failures, faults, ret_steps, call_checks;
static struct range libc_text, prog_text;
static char first_failure[256];
static bool verbose;
static sigjmp_buf fault_env;
static volatile bool in_unwind;

/* Functions a step may be in without the function under test above it. */
static struct range step_run_fn, trap_set_fn, trap_clear_fn, rows_fn;
static struct range sentinel_fn;
static unsigned long sentinel_checks;	/* at sentinel_call's frame */
static struct range test_fn;		/* do_X of the case */

/*
 * __clone, found without a PLT slot of this program's, and its region
 * without a return address: from the end of the system call to label 2
 * (the parent's exit; label 4, the error path, follows it).
 */
static uintptr_t clone_addr;
static struct range clone_region;
static int clone_phase;			/* 1 success, 2 error, 0 other */
static unsigned clone_region_steps[3];

/* The child of __clone.  */
static bool clone_child_checks;
static unsigned long clone_child_steps, clone_child_failures;

/* The exit status of the last child: -1 none, -2 killed or lost.  */
static int child_status = -1;

/* The through_sigtramp case: only steps in cfi_rows() count.  */
static bool sigtramp_walk;
static unsigned long rows_steps, rows_failures;
static int rows_first_ok = -1;		/* the step at cfi_rows' pushq */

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

/* The range of the function at addr, from its unwind information. */
static void
function_of(uintptr_t addr, struct range *r)
{
	unw_context_t uctx;
	unw_cursor_t cur;
	unw_proc_info_t pi;

	ATF_REQUIRE(unw_getcontext(&uctx) == 0);
	ATF_REQUIRE(unw_init_local(&cur, &uctx) == 0);
	ATF_REQUIRE(unw_set_reg(&cur, UNW_REG_IP, addr) == 0);
	ATF_REQUIRE_MSG(unw_get_proc_info(&cur, &pi) == 0,
	    "no unwind information at %#jx", (uintmax_t)addr);
	r->lo = pi.start_ip;
	r->hi = pi.end_ip;
}

static void
say(const char *line, int len)
{

	if (len > 0)
		(void)write(STDERR_FILENO, line, (size_t)len);
}

/*
 * The walk the normal way: _Unwind_Backtrace from here, through the
 * signal trampoline if called from a handler.  (Not backtrace(3): it
 * drops the last frame it finds, taking it for the one below ___start.)
 */
struct bwalk {
	void **frames;
	size_t n, max;
	unw_word_t *regs;	/* if set: the saved registers at frame 2 */
};

static _Unwind_Reason_Code
walk_frame(struct _Unwind_Context *ctx, void *arg)
{
	struct bwalk *w = arg;
	size_t i;

	if (w->n == w->max)
		return _URC_END_OF_STACK;	/* enough */
	if (w->regs != NULL && w->n == 2) {
		for (i = 0; i < NSAVED; i++)
			w->regs[i] = _Unwind_GetGR(ctx, saved_regs[i]);
	}
	w->frames[w->n++] = (void *)_Unwind_GetIP(ctx);
	return _URC_NO_REASON;
}

/* The return addresses and interrupted addresses above the caller. */
static size_t __noinline
unwind(void **frames, size_t max, unw_word_t *regs)
{
	struct bwalk w = { .frames = frames, .n = 0, .max = max,
	    .regs = regs };

	(void)_Unwind_Backtrace(walk_frame, &w);
	return w.n;
}

/*
 * The rule at a one-byte ret that ends its function.  The walk cannot
 * ask libunwind for it (pc + 1 is past the function), so the FDE is
 * read here: its CIE's and its own instructions are run to the end,
 * which is the rule at the last instruction, keeping only the CFA and
 * the return address.  At a ret they must be %rsp + 8 and CFA - 8.
 */
static uint64_t
uleb(const uint8_t **pp)
{
	uint64_t v = 0;
	unsigned shift = 0;
	uint8_t b;

	do {
		b = *(*pp)++;
		if (shift < 64)
			v |= (uint64_t)(b & 0x7f) << shift;
		shift += 7;
	} while (b & 0x80);
	return v;
}

static int64_t
sleb(const uint8_t **pp)
{
	int64_t v = 0;
	unsigned shift = 0;
	uint8_t b;

	do {
		b = *(*pp)++;
		if (shift < 64)
			v |= (int64_t)(b & 0x7f) << shift;
		shift += 7;
	} while (b & 0x80);
	if (shift < 64 && (b & 0x40))
		v |= -((int64_t)1 << shift);
	return v;
}

/* Bytes of a pointer in encoding enc (DW_EH_PE_*), or 0 if unknown.  */
static size_t
enc_size(uint8_t enc, const uint8_t *p)
{
	const uint8_t *q = p;

	if ((enc & 0x70) == 0x50)		/* DW_EH_PE_aligned */
		return 0;
	switch (enc & 0x0f) {
	case 0x00: case 0x04: case 0x0c:	return 8;
	case 0x02: case 0x0a:			return 2;
	case 0x03: case 0x0b:			return 4;
	case 0x01: (void)uleb(&q);		return (size_t)(q - p);
	case 0x09: (void)sleb(&q);		return (size_t)(q - p);
	default:				return 0;
	}
}

enum ra_kind { RA_OFFSET, RA_OTHER };

struct cfa_state {
	uint64_t cfa_reg;
	int64_t cfa_off;
	enum ra_kind ra;
	int64_t ra_off;
};

/*
 * Run instructions [p, end) for the rows at or before pc, the location
 * starting at loc (code_align: the CIE's factor); false on anything not
 * understood.  For a CIE, pc is ~0: all of its instructions apply.
 */
static bool
cfa_run(const uint8_t *p, const uint8_t *end, uint64_t code_align,
    int64_t data_align, uintptr_t loc, uintptr_t pc,
    const struct cfa_state *init, struct cfa_state *st)
{
	struct cfa_state stack[8];
	unsigned depth = 0;
	uint64_t reg, delta;
	uint16_t d2;
	uint32_t d4;
	size_t sz;

	while (p < end) {
		uint8_t op = *p++;

		switch (op & 0xc0) {
		case 0x40:		/* advance_loc */
			loc += (op & 0x3f) * code_align;
			if (loc > pc)
				return true;
			continue;
		case 0x80:		/* offset */
			reg = op & 0x3f;
			if (reg == UNW_X86_64_RIP) {
				st->ra = RA_OFFSET;
				st->ra_off = (int64_t)uleb(&p) * data_align;
			} else
				(void)uleb(&p);
			continue;
		case 0xc0:		/* restore */
			if ((op & 0x3f) == UNW_X86_64_RIP && init != NULL) {
				st->ra = init->ra;
				st->ra_off = init->ra_off;
			}
			continue;
		}
		switch (op) {
		case 0x00:		/* nop */
			break;
		case 0x02:		/* advance_loc1 */
		case 0x03:		/* advance_loc2 */
		case 0x04:		/* advance_loc4 */
			if (op == 0x02) {
				delta = *p;
				p += 1;
			} else if (op == 0x03) {
				memcpy(&d2, p, 2);
				delta = d2;
				p += 2;
			} else {
				memcpy(&d4, p, 4);
				delta = d4;
				p += 4;
			}
			loc += delta * code_align;
			if (loc > pc)
				return true;
			break;
		case 0x05:		/* offset_extended */
		case 0x2f:		/* GNU_negative_offset_extended */
			reg = uleb(&p);
			if (reg == UNW_X86_64_RIP) {
				st->ra = RA_OFFSET;
				st->ra_off = (int64_t)uleb(&p) * data_align *
				    (op == 0x2f ? -1 : 1);
			} else
				(void)uleb(&p);
			break;
		case 0x06:		/* restore_extended */
			if (uleb(&p) == UNW_X86_64_RIP && init != NULL) {
				st->ra = init->ra;
				st->ra_off = init->ra_off;
			}
			break;
		case 0x07:		/* undefined */
		case 0x08:		/* same_value */
			if (uleb(&p) == UNW_X86_64_RIP)
				st->ra = RA_OTHER;
			break;
		case 0x09:		/* register */
			if (uleb(&p) == UNW_X86_64_RIP)
				st->ra = RA_OTHER;
			(void)uleb(&p);
			break;
		case 0x0a:		/* remember_state */
			if (depth == __arraycount(stack))
				return false;
			stack[depth++] = *st;
			break;
		case 0x0b:		/* restore_state */
			if (depth == 0)
				return false;
			*st = stack[--depth];
			break;
		case 0x0c:		/* def_cfa */
			st->cfa_reg = uleb(&p);
			st->cfa_off = (int64_t)uleb(&p);
			break;
		case 0x0d:		/* def_cfa_register */
			st->cfa_reg = uleb(&p);
			break;
		case 0x0e:		/* def_cfa_offset */
			st->cfa_off = (int64_t)uleb(&p);
			break;
		case 0x10:		/* expression */
		case 0x16:		/* val_expression */
			if (uleb(&p) == UNW_X86_64_RIP)
				st->ra = RA_OTHER;
			sz = uleb(&p);
			p += sz;
			break;
		case 0x11:		/* offset_extended_sf */
			reg = uleb(&p);
			if (reg == UNW_X86_64_RIP) {
				st->ra = RA_OFFSET;
				st->ra_off = sleb(&p) * data_align;
			} else
				(void)sleb(&p);
			break;
		case 0x12:		/* def_cfa_sf */
			st->cfa_reg = uleb(&p);
			st->cfa_off = sleb(&p) * data_align;
			break;
		case 0x13:		/* def_cfa_offset_sf */
			st->cfa_off = sleb(&p) * data_align;
			break;
		case 0x14:		/* val_offset */
			if (uleb(&p) == UNW_X86_64_RIP)
				st->ra = RA_OTHER;
			(void)uleb(&p);
			break;
		case 0x15:		/* val_offset_sf */
			if (uleb(&p) == UNW_X86_64_RIP)
				st->ra = RA_OTHER;
			(void)sleb(&p);
			break;
		case 0x2e:		/* GNU_args_size */
			(void)uleb(&p);
			break;
		default:	/* set_loc, def_cfa_expression, others */
			return false;
		}
	}
	return true;
}

static bool
ret_rule_ok(uintptr_t pc)
{
	struct dwarf_eh_bases bases;
	const uint8_t *fde, *cie, *p, *end, *aug, *augdata;
	struct cfa_state init, st;
	uint8_t fde_enc = 0;
	uint64_t code_align;
	int64_t data_align;
	uint32_t len;
	size_t sz;

	if ((fde = _Unwind_Find_FDE((const void *)pc, &bases)) == NULL)
		return false;
	memcpy(&len, fde, 4);
	if (len == 0 || len == 0xffffffff)
		return false;
	end = fde + 4 + len;
	memcpy(&len, fde + 4, 4);
	cie = fde + 4 - len;

	/* The CIE: version 1 or 3, augmentation "z..." or "".  */
	memcpy(&len, cie, 4);
	if (len == 0 || len == 0xffffffff || (cie[8] != 1 && cie[8] != 3))
		return false;
	p = cie + 9;			/* length, id, version */
	aug = p;
	p += strlen((const char *)aug) + 1;
	code_align = uleb(&p);
	data_align = sleb(&p);
	if (cie[8] == 1)
		p++;			/* return address register */
	else
		(void)uleb(&p);
	augdata = NULL;
	if (aug[0] == 'z') {
		sz = uleb(&p);
		augdata = p + sz;
		for (const uint8_t *a = aug + 1; *a != '\0'; a++) {
			switch (*a) {
			case 'R':
				fde_enc = *p++;
				break;
			case 'L':
				p++;
				break;
			case 'P':
				p++;
				if ((sz = enc_size(p[-1], p)) == 0)
					return false;
				p += sz;
				break;
			case 'S':
				break;
			default:
				return false;
			}
		}
		p = augdata;
	} else if (aug[0] != '\0')
		return false;
	memset(&init, 0, sizeof(init));
	init.ra = RA_OTHER;
	if (!cfa_run(p, cie + 4 + len, code_align, data_align, 0, ~(uintptr_t)0,
		NULL, &init))
		return false;

	/* The FDE: CIE pointer, pc_begin, pc_range, augmentation.  */
	p = fde + 8;
	if ((sz = enc_size(fde_enc, p)) == 0)
		return false;
	p += sz;
	if ((sz = enc_size(fde_enc & 0x0f, p)) == 0)
		return false;
	p += sz;
	if (augdata != NULL) {
		sz = uleb(&p);
		p += sz;
	}
	st = init;
	if (!cfa_run(p, end, code_align, data_align, (uintptr_t)bases.func,
		pc, &init, &st))
		return false;
	return st.cfa_reg == UNW_X86_64_RSP && st.cfa_off == 8 &&
	    st.ra == RA_OFFSET && st.ra_off == -8;
}

/*
 * The walk from an interrupted context: frames[0] is the interrupted
 * pc, then the callers, with the saved registers at each.  w->n is 0 if
 * pc has no unwind information.
 */
static void
unwind_context(const ucontext_t *uc, struct walk *w)
{
	/*
	 * In DWARF register order (UNW_X86_64_RAX = 0 ... R15 = 15), so
	 * regs[n] is DWARF register n: saved_regs[] indexes it that way.
	 */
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
	size_t i;
	int r;

	w->n = 0;
	w->stopped = w->bad_ret = false;
	if (unw_getcontext(&uctx) != 0 || unw_init_local(&cur, &uctx) != 0)
		return;
	for (i = 0; i < __arraycount(regs); i++) {
		if (unw_set_reg(&cur, regs[i].unw,
			(unw_word_t)g[regs[i].mc]) != 0)
			return;
	}
	if (unw_set_reg(&cur, UNW_REG_IP, pc) != 0 ||
	    unw_get_proc_info(&cur, &pi) != 0)
		return;
	w->frames[0] = (void *)pc;
	for (i = 0; i < NSAVED; i++)
		w->regs[0][i] = g[regs[saved_regs[i]].mc];
	w->sp[0] = g[_REG_RSP];
	w->n = 1;
	if (pc + 1 < pi.end_ip) {
		/* The rule at pc applies, the next instruction's does not. */
		if (unw_set_reg(&cur, UNW_REG_IP, pc + 1) != 0)
			return;
	} else if (*(const uint8_t *)pc == 0xc3) {
		/*
		 * A one-byte ret that ends its function: pc + 1 is past it.
		 * Its rule must say the return address is on top of the
		 * stack; then continue from the caller.
		 */
		const uintptr_t sp = g[_REG_RSP];

		ret_steps++;
		if (verbose)
			say("  ret ending its function\n", 26);
		if (!ret_rule_ok(pc)) {
			w->bad_ret = true;
			return;
		}
		if (unw_set_reg(&cur, UNW_REG_SP, sp + 8) != 0 ||
		    unw_set_reg(&cur, UNW_REG_IP,
			*(const uintptr_t *)sp) != 0)
			return;
		w->frames[1] = *(void *const *)sp;
		memcpy(w->regs[1], w->regs[0], sizeof(w->regs[0]));
		w->sp[1] = sp + 8;
		w->n = 2;
	} else {
		return;
	}
	while (w->n < MAXFRAMES && (r = unw_step(&cur)) > 0) {
		if (unw_get_reg(&cur, UNW_REG_IP, &ip) != 0)
			return;
		w->frames[w->n] = (void *)ip;
		for (i = 0; i < NSAVED; i++) {
			if (unw_get_reg(&cur, saved_regs[i],
				&w->regs[w->n][i]) != 0)
				return;
		}
		if (unw_get_reg(&cur, UNW_REG_SP, &w->sp[w->n]) != 0)
			return;
		w->n++;
	}
	/* Stopped: the step ended for want of a return address.  */
	w->stopped = w->n < MAXFRAMES && r == 0 &&
	    unw_get_reg(&cur, UNW_REG_IP, &ip) == 0 && ip == 0;
}

/*
 * Wrong unwind rules send the unwinder to read arbitrary memory; a fault
 * there counts as a failed step, not a crashed test.
 */
static void __noinline
guarded_walk(const ucontext_t *uc, struct walk *w)
{

	w->n = 0;
	w->stopped = w->bad_ret = false;
	if (sigsetjmp(fault_env, 1) != 0) {
		faults++;
		w->n = 0;
	} else {
		in_unwind = true;
		if (uc != NULL)
			unwind_context(uc, w);
		else
			w->n = unwind(w->frames, MAXFRAMES, NULL);
	}
	in_unwind = false;
}

/* A walk that must end at pc: one frame, then no return address.  */
static bool
stops_at(const struct walk *w, uintptr_t pc)
{
	return w->n == 1 && (uintptr_t)w->frames[0] == pc && w->stopped;
}

/*
 * In the child of __clone, from the system call on, the stub is the
 * outermost frame on the child's new stack: the walk must stop at the
 * interrupted address, not walk past the top of that stack.
 */
static void
check_clone_child(const ucontext_t *uc, uintptr_t pc)
{
	struct walk w;

	if (!in_range(&clone_region, pc))
		return;
	clone_child_steps++;
	guarded_walk(uc, &w);
	if (!stops_at(&w, pc))
		clone_child_failures++;
	if (verbose) {
		char line[128];

		say(line, snprintf(line, sizeof(line),
		    "child step %#jx: %zu frames, last %p, %s\n",
		    (uintmax_t)pc, w.n, w.n > 0 ? w.frames[w.n - 1] : NULL,
		    w.stopped ? "stopped" : "not stopped"));
	}
}

/*
 * After a call instruction, at the callee's first instruction (the
 * stack pointer moved down by 8 to a return address just after the
 * previous step): remember the call with the caller's registers.
 */
static uintptr_t prev_pc, prev_sp;

static void
record_call(const ucontext_t *uc)
{
	static const int mc[] = {
		_REG_RBX, _REG_RBP, _REG_R12, _REG_R13, _REG_R14, _REG_R15,
	};
	const __greg_t *g = uc->uc_mcontext.__gregs;
	const uintptr_t pc = g[_REG_RIP], rsp = g[_REG_RSP];
	const uintptr_t ppc = prev_pc, psp = prev_sp;
	struct call *c;
	unw_word_t ra;
	size_t i;

	__CTASSERT(__arraycount(mc) == NSAVED);
	prev_pc = pc;
	prev_sp = rsp;
	if (psp == 0 || rsp != psp - 8)
		return;
	ra = *(const unw_word_t *)rsp;
	if (ra <= ppc || ra > ppc + 15)
		return;
	for (i = 0; i < ncalls; i++) {
		if (calls[i].ra == ra && calls[i].sp == rsp + 8)
			break;
	}
	if (i == ncalls) {
		if (ncalls == __arraycount(calls))
			return;
		ncalls++;
	}
	c = &calls[i];
	c->ra = ra;
	c->sp = rsp + 8;
	for (i = 0; i < NSAVED; i++)
		c->regs[i] = g[mc[i]];
}

/* Does every frame of a call in progress have its caller's registers? */
static bool
calls_match(const struct walk *w)
{
	size_t f, i;

	for (f = 1; f < w->n; f++) {
		for (i = 0; i < ncalls; i++) {
			if (calls[i].ra != (unw_word_t)w->frames[f] ||
			    calls[i].sp != w->sp[f])
				continue;
			call_checks++;
			if (in_range(&sentinel_fn, calls[i].ra))
				sentinel_checks++;
			if (memcmp(calls[i].regs, w->regs[f],
				sizeof(calls[i].regs)) != 0) {
				if (verbose) {
					char line[160];
					size_t r;

					for (r = 0; r < NSAVED; r++) {
						if (calls[i].regs[r] !=
						    w->regs[f][r])
							break;
					}
					say(line, snprintf(line, sizeof(line),
					    "  frame %zu (%#jx): register %d "
					    "%#jx, at entry %#jx\n", f,
					    (uintmax_t)calls[i].ra,
					    saved_regs[r],
					    (uintmax_t)w->regs[f][r],
					    (uintmax_t)calls[i].regs[r]));
				}
				return false;
			}
		}
	}
	return true;
}

/*
 * Do the frames start at pc and end in step_run()'s callers, with the
 * callee-saved registers step_run() saw at the first of those?  Steps
 * outside step_run(), the trap flag helpers and cfi_rows() also need
 * the function under test among the frames before the callers, or a
 * wrong frame size could have skipped it.
 */
static const char *
reaches_callers(const void *const *frames, const unw_word_t (*regs)[NSAVED],
    size_t n, uintptr_t pc)
{
	size_t j, k;

	/* base[0] is in unwind(), base[1] in step_run(): skip both. */
	if (n == 0 || (uintptr_t)frames[0] != pc)
		return "pc not first";
	if (n < nbase - 1)
		return "too few frames";
	k = n - (nbase - 2);
	if (memcmp(&frames[k], &base[2], (nbase - 2) * sizeof(base[0])) != 0)
		return "callers not reached";
	if (regs != NULL &&
	    memcmp(regs[k], base_regs, sizeof(base_regs)) != 0)
		return "callee-saved registers differ";
	if (in_range(&step_run_fn, pc) || in_range(&trap_set_fn, pc) ||
	    in_range(&trap_clear_fn, pc) || in_range(&rows_fn, pc))
		return NULL;
	for (j = 0; j < k; j++) {
		if (in_range(&test_fn, (uintptr_t)frames[j]))
			return NULL;
	}
	return "function under test skipped";
}

static void
handler(int sig, siginfo_t *si, void *ctx)
{
	const ucontext_t *uc = ctx;
	uintptr_t pc = (uintptr_t)_UC_MACHINE_PC(uc);
	struct walk w;
	const char *why;

	/* Children of fork, vfork and clone inherit the trap flag. */
	if (getpid() != parent) {
		if (clone_child_checks)
			check_clone_child(uc, pc);
		return;
	}

	/* A new call at this call site and stack pointer? */
	record_call(uc);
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
		size_t i;

		if (!in_range(&rows_fn, pc))
			return;
		rows_steps++;
		guarded_walk(NULL, &w);
		for (i = 0; i < w.n && (uintptr_t)w.frames[i] != pc; i++)
			continue;
		why = i < w.n ? reaches_callers((const void *const *)
		    &w.frames[i], NULL, w.n - i, pc) : "pc not found";
		if (pc == rows_fn.lo)
			rows_first_ok = why == NULL;
		else if (why != NULL)
			rows_failures++;
		if (verbose && why != NULL) {
			char line[96];

			say(line, snprintf(line, sizeof(line),
			    "  FAIL %zu frames: %s\n", w.n, why));
		}
		return;
	}

	guarded_walk(uc, &w);
	if (in_range(&clone_region, pc)) {
		/*
		 * The parent runs the first instructions of __clone's region
		 * without a return address too (jc, cmpl, jne; on the error
		 * path only jc): its walk must stop there as well.
		 */
		clone_region_steps[clone_phase]++;
		why = stops_at(&w, pc) ? NULL : "must stop at pc";
	} else {
		why = reaches_callers((const void *const *)w.frames,
		    (const unw_word_t (*)[NSAVED])w.regs, w.n, pc);
		if (why == NULL && !calls_match(&w))
			why = "a caller's callee-saved registers differ";
		if (w.bad_ret)
			why = "the rule at a final ret is not CFA = %rsp + 8, "
			    "return address at CFA - 8";
	}
	if (why == NULL)
		return;

	if (verbose) {
		char line[96];

		say(line, snprintf(line, sizeof(line), "  FAIL %zu frames: %s\n",
		    w.n, why));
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
		    "pc %#jx (%s+%#jx, %s), %zu frames: %s",
		    (uintmax_t)pc, sym, (uintmax_t)off,
		    in_range(&libc_text, pc) ? "libc" : "not libc", w.n, why);
	}
}

/*
 * __clone's region without a return address, by address: after the
 * system call come jc 4f, cmpl $0,%eax and jne 2f; it ends at 2, which
 * comes before 4.
 */
static void
find_clone_region(void)
{
	const uint8_t *p = (const uint8_t *)clone_addr;
	const uint8_t *q;
	uintptr_t to2, to4;
	int i;

	for (i = 0; i < 64; i++) {
		if (p[i] == 0x0f && p[i + 1] == 0x05)
			break;
	}
	ATF_REQUIRE_MSG(i < 64, "no syscall instruction in __clone");
	q = p + i + 2;
	clone_region.lo = (uintptr_t)q;
	if (q[0] == 0x72) {			/* jc rel8 */
		to4 = (uintptr_t)q + 2 + (int8_t)q[1];
		q += 2;
	} else {
		ATF_REQUIRE_MSG(q[0] == 0x0f && q[1] == 0x82,
		    "__clone: no jc after the system call");
		int32_t rel;

		memcpy(&rel, q + 2, 4);
		to4 = (uintptr_t)q + 6 + rel;
		q += 6;
	}
	ATF_REQUIRE_MSG(q[0] == 0x83 && q[1] == 0xf8 && q[2] == 0x00,
	    "__clone: no cmpl $0,%%eax after jc");
	q += 3;
	if (q[0] == 0x75) {			/* jne rel8 */
		to2 = (uintptr_t)q + 2 + (int8_t)q[1];
	} else {
		ATF_REQUIRE_MSG(q[0] == 0x0f && q[1] == 0x85,
		    "__clone: no jne after cmpl");
		int32_t rel;

		memcpy(&rel, q + 2, 4);
		to2 = (uintptr_t)q + 6 + rel;
	}
	ATF_REQUIRE_MSG(to2 < to4, "__clone: label 2 not before label 4");
	clone_region.hi = to2;
}

void trap_flag_set(void);
void trap_flag_clear(void);
void cfi_rows_fn(void);

/*
 * sentinel_call(fn, a1, ..., a5) calls fn(a1, ..., a5) with distinct
 * values in the callee-saved registers (0x5a5a5a5a5a5a0001 in rbx, then
 * rbp, r12 to r15), so every rule for a saved register is checked: a
 * stub that saves one without its rule, or with a wrong offset, makes a
 * walk recover something other than the sentinel at sentinel_call's
 * frame (struct call).  On return it counts registers the stub did not
 * preserve in sentinel_clobbers, and with sentinel_child_exit set, a
 * child (fn returned 0) calls _exit(0) from there: the child of vfork
 * must not return into a frame the parent still owns.
 */
long sentinel_call(const void *, long, long, long, long, long);
extern volatile int sentinel_clobbers, sentinel_child_exit;
extern void (*sentinel_exit)(int);
volatile int sentinel_clobbers, sentinel_child_exit;
void (*sentinel_exit)(int) = _exit;
#define	SENTINEL_CALL(fn, a1, a2, a3, a4, a5)				\
	sentinel_call((const void *)(fn), (long)(a1), (long)(a2),	\
	    (long)(a3), (long)(a4), (long)(a5))

static void step_run(void (*)(void));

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
	find_clone_region();
	text_of((uintptr_t)&setup, &prog_text);
	function_of((uintptr_t)&step_run, &step_run_fn);
	function_of((uintptr_t)&trap_flag_set, &trap_set_fn);
	function_of((uintptr_t)&trap_flag_clear, &trap_clear_fn);
	function_of((uintptr_t)&cfi_rows_fn, &rows_fn);
	function_of((uintptr_t)&sentinel_call, &sentinel_fn);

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
 * cfi_rows_fn() has a rule starting at each instruction after the
 * first, for the through_sigtramp case.  It pushes a zero: the rule
 * before addq takes that for the return address, so the wrong rule ends
 * the walk there instead of finding the callers by chance.
 */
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
"	.cfi_startproc\n"
"	pushq	$0\n"
"	.cfi_adjust_cfa_offset 8\n"
"	addq	$8,%rsp\n"
"	.cfi_adjust_cfa_offset -8\n"
"	ret\n"
"	.cfi_endproc\n"
"	.size	cfi_rows_fn, .-cfi_rows_fn\n"
"	.p2align 4\n"
"	.globl	sentinel_call\n"
"	.type	sentinel_call,@function\n"
"sentinel_call:\n"
"	.cfi_startproc\n"
"	pushq	%rbp\n"
"	.cfi_adjust_cfa_offset 8\n"
"	.cfi_rel_offset rbp, 0\n"
"	pushq	%rbx\n"
"	.cfi_adjust_cfa_offset 8\n"
"	.cfi_rel_offset rbx, 0\n"
"	pushq	%r12\n"
"	.cfi_adjust_cfa_offset 8\n"
"	.cfi_rel_offset r12, 0\n"
"	pushq	%r13\n"
"	.cfi_adjust_cfa_offset 8\n"
"	.cfi_rel_offset r13, 0\n"
"	pushq	%r14\n"
"	.cfi_adjust_cfa_offset 8\n"
"	.cfi_rel_offset r14, 0\n"
"	pushq	%r15\n"
"	.cfi_adjust_cfa_offset 8\n"
"	.cfi_rel_offset r15, 0\n"
"	subq	$8,%rsp\n"
"	.cfi_adjust_cfa_offset 8\n"
"	movq	%rdi,%r11\n"
"	movq	%rsi,%rdi\n"
"	movq	%rdx,%rsi\n"
"	movq	%rcx,%rdx\n"
"	movq	%r8,%rcx\n"
"	movq	%r9,%r8\n"
"	movabsq	$0x5a5a5a5a5a5a0001,%rbx\n"
"	movabsq	$0x5a5a5a5a5a5a0002,%rbp\n"
"	movabsq	$0x5a5a5a5a5a5a0003,%r12\n"
"	movabsq	$0x5a5a5a5a5a5a0004,%r13\n"
"	movabsq	$0x5a5a5a5a5a5a0005,%r14\n"
"	movabsq	$0x5a5a5a5a5a5a0006,%r15\n"
"	xorl	%eax,%eax\n"
"	call	*%r11\n"
"	movabsq	$0x5a5a5a5a5a5a0001,%r11\n"
"	cmpq	%r11,%rbx\n"
"	jne	1f\n"
"	movabsq	$0x5a5a5a5a5a5a0002,%r11\n"
"	cmpq	%r11,%rbp\n"
"	jne	1f\n"
"	movabsq	$0x5a5a5a5a5a5a0003,%r11\n"
"	cmpq	%r11,%r12\n"
"	jne	1f\n"
"	movabsq	$0x5a5a5a5a5a5a0004,%r11\n"
"	cmpq	%r11,%r13\n"
"	jne	1f\n"
"	movabsq	$0x5a5a5a5a5a5a0005,%r11\n"
"	cmpq	%r11,%r14\n"
"	jne	1f\n"
"	movabsq	$0x5a5a5a5a5a5a0006,%r11\n"
"	cmpq	%r11,%r15\n"
"	je	2f\n"
"1:	lock incl sentinel_clobbers(%rip)\n"
"2:	cmpl	$0,sentinel_child_exit(%rip)\n"
"	je	3f\n"
"	testq	%rax,%rax\n"
"	jne	3f\n"
"	xorl	%edi,%edi\n"
"	call	*sentinel_exit(%rip)\n"
"3:	addq	$8,%rsp\n"
"	.cfi_adjust_cfa_offset -8\n"
"	popq	%r15\n"
"	.cfi_adjust_cfa_offset -8\n"
"	.cfi_restore r15\n"
"	popq	%r14\n"
"	.cfi_adjust_cfa_offset -8\n"
"	.cfi_restore r14\n"
"	popq	%r13\n"
"	.cfi_adjust_cfa_offset -8\n"
"	.cfi_restore r13\n"
"	popq	%r12\n"
"	.cfi_adjust_cfa_offset -8\n"
"	.cfi_restore r12\n"
"	popq	%rbx\n"
"	.cfi_adjust_cfa_offset -8\n"
"	.cfi_restore rbx\n"
"	popq	%rbp\n"
"	.cfi_adjust_cfa_offset -8\n"
"	.cfi_restore rbp\n"
"	ret\n"
"	.cfi_endproc\n"
"	.size	sentinel_call, .-sentinel_call\n"
);

static void __noinline
step_run(void (*fn)(void))
{

	nbase = unwind(base, MAXFRAMES, base_regs);
	ATF_REQUIRE(nbase >= 3);

	trap_flag_set();
	(*fn)();
	trap_flag_clear();
}

static void
run(void (*fn)(void))
{

	setup();
	function_of((uintptr_t)fn, &test_fn);
	/*
	 * Run once untraced, so that lazy binding has resolved the PLT
	 * slots: stepping would otherwise go through ld.elf_so's
	 * _rtld_bind_start, which has no unwind information.
	 */
	(*fn)();
	child_status = -1;
	memset(clone_region_steps, 0, sizeof(clone_region_steps));
	ncalls = 0;
	prev_pc = prev_sp = 0;
	sentinel_checks = 0;
	sentinel_clobbers = 0;
	step_run(fn);
	printf("%lu steps: %lu in libc, %lu in the program, %lu elsewhere "
	    "(not checked); %lu at a ret ending its function; %lu caller "
	    "frames' registers checked (%lu with sentinels); %lu failures "
	    "(%lu faults in the unwinder)\n", steps, libc_steps, prog_steps,
	    other_steps, ret_steps, call_checks, sentinel_checks, failures,
	    faults);
}

static void
check(void (*fn)(void))
{

	run(fn);
	ATF_REQUIRE_MSG(steps > 0, "no step was taken");
	ATF_REQUIRE_MSG(libc_steps > 0, "no step in libc");
	ATF_REQUIRE_MSG(sentinel_checks > 0, "no walk went through "
	    "sentinel_call's frame");
	ATF_CHECK_MSG(sentinel_clobbers == 0, "%d calls did not preserve "
	    "the callee-saved registers", sentinel_clobbers);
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

	if ((int)SENTINEL_CALL(pipe, fds, 0, 0, 0, 0) == 0) {
		close(fds[0]);
		close(fds[1]);
	}
}
STUB_TC(pipe, "Unwind from every instruction of pipe(2)")

static void
do_fork(void)
{
	pid_t pid;

	pid = (pid_t)SENTINEL_CALL(fork, 0, 0, 0, 0, 0);
	if (pid == 0)
		_exit(0);
	wait_child(pid);
}
STUB_CHILD_TC(fork, "Unwind from every instruction of fork(2)")

static void
do_vfork(void)
{
	pid_t pid;

	/* The child exits in sentinel_call(), not returning here. */
	sentinel_child_exit = 1;
	pid = (pid_t)SENTINEL_CALL(vfork, 0, 0, 0, 0, 0);
	sentinel_child_exit = 0;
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
	const void *clonep = (const void *)clone_addr;
	void *stack = clone_area.stack + sizeof(clone_area.stack);
	pid_t pid;

	for (size_t i = 0; i < __arraycount(clone_area.above); i++)
		clone_area.above[i] = (void *)((uintptr_t)clone_child + 1);
	clone_phase = 1;
	pid = (pid_t)SENTINEL_CALL(clonep, clone_child, stack, SIGCHLD, 0, 0);
	wait_child(pid);
	/* The system call's error path: the kernel refuses CLONE_PTRACE. */
	clone_phase = 2;
	(void)SENTINEL_CALL(clonep, clone_child, stack, CLONE_PTRACE | SIGCHLD,
	    0, 0);
	/* The error path before the system call. */
	clone_phase = 0;
	(void)SENTINEL_CALL(clonep, 0, 0, SIGCHLD, 0, 0);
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
	ATF_CHECK_MSG(clone_region_steps[1] == 3, "%u steps in __clone's "
	    "region without a return address on success, expected 3",
	    clone_region_steps[1]);
	ATF_CHECK_MSG(clone_region_steps[2] == 1, "%u steps in __clone's "
	    "region without a return address on error, expected 1",
	    clone_region_steps[2]);
	ATF_CHECK_MSG(clone_region_steps[0] == 0, "%u steps in __clone's "
	    "region without a system call", clone_region_steps[0]);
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

	(void)SENTINEL_CALL(getcontext, &uc, 0, 0, 0, 0);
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
	(void)SENTINEL_CALL(swapcontext, &uc, ucp, 0, 0, 0);
}
STUB_TC(swapcontext, "Unwind from every instruction of swapcontext(3)")

static void
do_ptrace(void)
{

	/* Fails with EINVAL: the path through __cerror. */
	(void)SENTINEL_CALL(ptrace, PT_ATTACH, getpid(), 0, 0, 0);
}
STUB_TC(ptrace, "Unwind from every instruction of ptrace(2) and __cerror")

static void
do_brk(void)
{
	void *cur;

	cur = (void *)SENTINEL_CALL(sbrk, 0, 0, 0, 0, 0);
	if (cur != (void *)-1)
		(void)SENTINEL_CALL(brk, cur, 0, 0, 0, 0);
}
STUB_TC(brk, "Unwind from every instruction of sbrk(2) and brk(2)")

static void
do_syscall(void)
{

	(void)SENTINEL_CALL(syscall, SYS_getpid, 0, 0, 0, 0);
	(void)SENTINEL_CALL(__syscall, SYS_getpid, 0, 0, 0, 0);
	/* Fails with EINVAL. */
	(void)SENTINEL_CALL(shmat, -1, 0, 0, 0, 0);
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
	 * No rule starts at the first instruction, so the walk through
	 * __sigtramp2 must work there: this checks the trampoline's rules.
	 */
	ATF_CHECK_MSG(rows_first_ok == 1, "no walk through the trampoline "
	    "from the first instruction");
	/*
	 * LLVM libunwind applies the rule in force before the address of
	 * the frame a signal interrupted (parseFDEInstructions(),
	 * codeOffset < pcoffset), not the one starting there, as libgcc
	 * does: the steps at addq and ret unwind with the wrong frame
	 * size.  Passes once libunwind is fixed; then drop the marker.
	 */
	atf_tc_expect_fail("libunwind ignores the unwind rule at the "
	    "address of a signal-interrupted instruction");
	ATF_CHECK_MSG(rows_failures == 0, "%lu of 2 steps after the first "
	    "did not unwind", rows_failures);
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
