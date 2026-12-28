/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/* The dynamic linker's functions, and syscall(2). */

#include "glibc.h"

#include <sys/mman.h>
#include <sys/random.h>
#include <sys/syscall.h>

#include <dlfcn.h>
#include <link_elf.h>
#include <lwp.h>
#include <sched.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <unwind.h>

/*
 * ld.elf_so looks at who calls to see where to search: that has to stay the
 * library, so its functions are jumped to, not called.
 */
#ifdef __clang__
#define	TAIL	[[clang::musttail]]
#else
#define	TAIL	[[gnu::musttail]]
#endif

static void *
to_handle(void *l)
{

	/* RTLD_NEXT is the same. */
	return l == NULL ? RTLD_DEFAULT : l;
}

#define	L_RTLD_NOLOAD	0x4
#define	L_RTLD_DEEPBIND	0x8

GLIBC(void *, dlopen, (const char *name, int l))
{

	/* The lower and higher ones are the same; DEEPBIND is a wish. */
	l = (l & ~(L_RTLD_NOLOAD | L_RTLD_DEEPBIND)) |
	    (l & L_RTLD_NOLOAD ? RTLD_NOLOAD : 0);
	TAIL return dlopen(name, l);
}

GLIBC(void *, dlsym, (void *handle, const char *name))
{

	handle = to_handle(handle);
	TAIL return dlsym(handle, name);
}

GLIBC(void *, dlvsym, (void *handle, const char *name, const char *version))
{

	handle = to_handle(handle);
	TAIL return dlvsym(handle, name, version);
}

/* There is one name space. */
GLIBC(void *, dlmopen, (long id, const char *name, int l))
{

	if (id != 0) {
		MISSING("dlmopen: another name space");
		(void)FAIL(EINVAL);
		return NULL;
	}
	l = (l & ~(L_RTLD_NOLOAD | L_RTLD_DEEPBIND)) |
	    (l & L_RTLD_NOLOAD ? RTLD_NOLOAD : 0);
	/* Another number of arguments, so this can't be a jump in C. */
	return dlopen(name, l);
}

GLIBC(int, dladdr1, (const void *p, Dl_info *info, void **extra, int what))
{
	Link_map *map;
	void *h;

	if (dladdr(p, info) == 0)
		return 0;
	switch (what) {
	case 0:
		return 1;
	case 2:			/* RTLD_DL_LINKMAP */
		h = dlopen(info->dli_fname, RTLD_LAZY | RTLD_NOLOAD);
		if (h == NULL || dlinfo(h, RTLD_DI_LINKMAP, &map) == -1)
			return 0;
		(void)dlclose(h);
		*extra = map;
		return 1;
	default:
		MISSING("dladdr1: request %d", what);
		return 0;
	}
}

GLIBC(int, dlinfo, (void *h, int what, void *p))
{

	switch (what) {
	case 1:			/* RTLD_DI_LMID */
		*(long *)p = 0;
		return 0;
	case 2:
		return dlinfo(h, RTLD_DI_LINKMAP, p);
	default:
		MISSING("dlinfo: request %d", what);
		return -1;
	}
}

struct trace {
	void	**p;
	int	n, max;
};

static _Unwind_Reason_Code
frame(struct _Unwind_Context *ctx, void *v)
{
	struct trace *t = v;

	if (t->n >= 0 && t->n < t->max)
		t->p[t->n] = (void *)_Unwind_GetIP(ctx);
	t->n++;
	return t->n >= t->max ? _URC_END_OF_STACK : _URC_NO_REASON;
}

GLIBC(int, backtrace, (void **p, int n))
{
	/* This function isn't a part of it. */
	struct trace t = { .p = p, .n = -1, .max = n };

	(void)_Unwind_Backtrace(frame, &t);
	return t.n < 0 ? 0 : t.n > n ? n : t.n;
}

/* Those of Linux/x86_64 that libraries call by number. */
GLIBC(long, syscall, (long nr, ...))
{
	unsigned long a[6];
	va_list ap;
	int r, op;

	extern int gl_openat(int, const char *, int, ...);
	extern void *gl_mmap(void *, size_t, int, int, int, off_t);
	extern int gl_madvise(void *, size_t, int);
	extern int gl_ioctl(int, unsigned long, ...);
	extern int gl_clock_gettime(int, struct timespec *);
	extern int gl_sched_getaffinity(pid_t, size_t, void *);
	extern int gl_sched_setaffinity(pid_t, size_t, const void *);

	va_start(ap, nr);
	for (size_t i = 0; i < __arraycount(a); i++)
		a[i] = va_arg(ap, unsigned long);
	va_end(ap);
#define	P(i)	((void *)a[i])

	switch (nr) {
	case 0:
		return E(read((int)a[0], P(1), a[2]));
	case 1:
		return E(write((int)a[0], P(1), a[2]));
	case 2:
		return gl_openat(-100, P(0), (int)a[1], (mode_t)a[2]);
	case 3:
		return E(close((int)a[0]));
	case 9:
		return (long)gl_mmap(P(0), a[1], (int)a[2], (int)a[3],
		    (int)a[4], (off_t)a[5]);
	case 11:
		return E(munmap(P(0), a[1]));
	case 16:
		return gl_ioctl((int)a[0], a[1], P(2));
	case 24:
		return E(sched_yield());
	case 28:
		return gl_madvise(P(0), a[1], (int)a[2]);
	case 39:
		return getpid();
	case 186:				/* gettid */
		return gl_tid();
	case 200:				/* tkill */
		return E(_lwp_kill((lwpid_t)a[0], gl_to_signo((int)a[1])));
	case 234:				/* tgkill */
		return E(_lwp_kill((lwpid_t)a[1], gl_to_signo((int)a[2])));
	case 202:				/* futex */
		op = (int)a[1] & 0x7f;
		if (op != 0 && op != 1 && op != 9 && op != 10) {
			MISSING("futex: operation %d", op);
			return FAIL(ENOSYS);
		}
		r = gl_futex(P(0), (int)a[1], (int)a[2], op == 0 || op == 9 ?
		    P(3) : NULL, (int)a[5]);
		if (r < 0) {
			gl_errno = gl_from_errno(-r);
			return -1;
		}
		return r;
	case 203:
		return gl_sched_setaffinity((pid_t)a[0], a[1], P(2));
	case 204:
		return gl_sched_getaffinity((pid_t)a[0], a[1], P(2));
	case 228:
		return gl_clock_gettime((int)a[0], P(1));
	case 257:
		return gl_openat((int)a[0], P(1), (int)a[2], (mode_t)a[3]);
	case 309:				/* getcpu */
		if (a[0] != 0)
			*(unsigned int *)P(0) = (unsigned int)sched_getcpu();
		if (a[1] != 0)
			*(unsigned int *)P(1) = 0;
		return 0;
	case 318:
		return E(getrandom(P(0), a[1], (unsigned int)a[2]));
	case 319:
		return E(memfd_create(P(0), (unsigned int)a[1]));

	/*
	 * Callers do without these: memory of a node (mbind and on, and
	 * move_pages), kcmp, membarrier, pidfd_open and pidfd_getfd.
	 */
	case 237:
	case 238:
	case 239:
	case 279:
	case 312:
	case 324:
	case 434:
	case 438:
		return FAIL(ENOSYS);
	}
	MISSING("syscall: number %ld", nr);
	return FAIL(ENOSYS);
}

GLIBC(pid_t, gettid, (void))
{

	return gl_tid();
}

GLIBC(int, tgkill, (pid_t pid, pid_t id, int l))
{

	return E(_lwp_kill(id, gl_to_signo(l)));
}
