/*      $NetBSD: procfs_linux.c,v 1.91 2026/04/11 12:21:32 fox Exp $      */

/*
 * Copyright (c) 2001 Wasabi Systems, Inc.
 * All rights reserved.
 *
 * Written by Frank van der Linden for Wasabi Systems, Inc.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *      This product includes software developed for the NetBSD Project by
 *      Wasabi Systems, Inc.
 * 4. The name of Wasabi Systems, Inc. may not be used to endorse
 *    or promote products derived from this software without specific prior
 *    written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY WASABI SYSTEMS, INC. ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL WASABI SYSTEMS, INC
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: procfs_linux.c,v 1.91 2026/04/11 12:21:32 fox Exp $");

#if defined(_KERNEL_OPT)
#include "opt_sysv.h"
#include "opt_mqueue.h"
#endif

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/cprng.h>
#include <sys/lwp.h>
#include <sys/once.h>
#include <sys/clockintr.h>
#include <sys/time.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/proc.h>
#include <sys/vnode.h>
#include <sys/wait.h>
#include <sys/exec.h>
#include <sys/resource.h>
#include <sys/resourcevar.h>
#include <sys/signal.h>
#include <sys/signalvar.h>
#include <sys/tty.h>
#include <sys/malloc.h>
#include <sys/iostat.h>
#include <sys/kmem.h>
#include <sys/rwlock.h>
#include <sys/mount.h>
#include <sys/conf.h>
#include <sys/sysctl.h>
#include <sys/kauth.h>
#include <sys/filedesc.h>
#ifdef SYSVMSG
#include <sys/msg.h>
#endif
#ifdef SYSVSEM
#include <sys/sem.h>
#endif
#ifdef SYSVSHM
#include <sys/shm.h>
#endif
#ifdef MQUEUE
#include <sys/mqueue.h>
#endif

#include <miscfs/procfs/procfs.h>

#include <compat/linux/common/linux_exec.h>
#include <compat/linux/common/linux_types.h>
/* The ports that have Linux emulation, and so Linux signal numbers. */
#if defined(__aarch64__) || defined(__alpha__) || defined(__amd64__) || \
    defined(__arm__) || defined(__i386__) || defined(__m68k__) || \
    defined(__mips__) || defined(__powerpc__)
#include <compat/linux/common/linux_signal.h>
#endif
#include <compat/linux32/common/linux32_sysctl.h>
#include <compat/linux/common/linux_prctl.h>

#include <uvm/uvm.h>
#include <uvm/uvm_extern.h>

extern struct devsw_conv *devsw_conv;
extern int max_devsw_convs;
#ifdef MQUEUE
extern u_int mq_open_max;
extern u_int mq_max_msgsize;
extern u_int mq_def_maxmsg;
extern u_int mq_max_maxmsg;
#endif


#define PGTOB(p)	((unsigned long)(p) << PAGE_SHIFT)
#define PGTOKB(p)	((unsigned long)(p) << (PAGE_SHIFT - 10))

#define LBFSZ (8 * 1024)

static void
get_proc_size_info(struct proc *p, struct vm_map *map, unsigned long *stext,
    unsigned long *etext, unsigned long *sstack)
{
	struct vm_map_entry *entry;

	*stext = 0;
	*etext = 0;
	*sstack = 0;

	vm_map_lock_read(map);

	for (entry = map->header.next; entry != &map->header;
	    entry = entry->next) {
		if (UVM_ET_ISSUBMAP(entry))
			continue;
		/* assume text is the first entry */
		if (*stext == *etext) {
			*stext = entry->start;
			*etext = entry->end;
			break;
		}
	}
#if defined(LINUX_USRSTACK32) && defined(USRSTACK32)
	if (strcmp(p->p_emul->e_name, "linux32") == 0 &&
	    LINUX_USRSTACK32 < USRSTACK32)
		*sstack = (unsigned long)LINUX_USRSTACK32;
	else
#endif
#ifdef LINUX_USRSTACK
	if (strcmp(p->p_emul->e_name, "linux") == 0 &&
	    LINUX_USRSTACK < USRSTACK)
		*sstack = (unsigned long)LINUX_USRSTACK;
	else
#endif
#ifdef	USRSTACK32
	if (strstr(p->p_emul->e_name, "32") != NULL)
		*sstack = (unsigned long)USRSTACK32;
	else
#endif
		*sstack = (unsigned long)USRSTACK;

	/*
	 * jdk 1.6 compares low <= addr && addr < high
	 * if we put addr == high, then the test fails
	 * so eat one page.
	 */
	*sstack -= PAGE_SIZE;

	vm_map_unlock_read(map);
}

/*
 * Linux compatible /proc/meminfo. Only active when the -o linux
 * mountflag is used.
 */
int
procfs_domeminfo(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	char *bf;
	int len;
	int error;
	long filepg, anonpg, freepg, availpg;

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	/* uvm_availmem() will sync the counters if needed. */
	freepg = (long)uvm_availmem(true);
	/* Pages of files, those of programs among them. */
	filepg = (long)(cpu_count_get(CPU_COUNT_FILECLEAN) +
	    cpu_count_get(CPU_COUNT_FILEDIRTY) +
	    cpu_count_get(CPU_COUNT_FILEUNKNOWN));
	anonpg = (long)(cpu_count_get(CPU_COUNT_ANONCLEAN) +
	    cpu_count_get(CPU_COUNT_ANONDIRTY) +
	    cpu_count_get(CPU_COUNT_ANONUNKNOWN));
	filepg = MAX(0, MIN(filepg, uvmexp.npages - freepg));
	/* What could be had without swapping: free pages and file pages. */
	availpg = freepg + filepg;

	len = snprintf(bf, LBFSZ,
		"MemTotal:       %8lu kB\n"
		"MemFree:        %8lu kB\n"
		"MemAvailable:   %8lu kB\n"
		"Buffers:        %8lu kB\n"
		"Cached:         %8lu kB\n"
		"SwapCached:     %8lu kB\n"
		"AnonPages:      %8lu kB\n"
		"SwapTotal:      %8lu kB\n"
		"SwapFree:       %8lu kB\n",
		PGTOKB(uvmexp.npages),
		PGTOKB(freepg),
		PGTOKB(availpg),
		0UL,
		PGTOKB(filepg),
		0UL,
		PGTOKB(MAX(0, anonpg)),
		PGTOKB(uvmexp.swpages),
		PGTOKB(uvmexp.swpages - uvmexp.swpginuse));

	error = uiomove_frombuf(bf, len, uio);
	free(bf, M_TEMP);
	return error;
}

/*
 * Linux compatible /proc/devices. Only active when the -o linux
 * mountflag is used.
 */
int
procfs_dodevices(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	char *bf;
	int offset = 0;
	int i, error = ENAMETOOLONG;

	/* XXX elad - may need filtering. */

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	offset += snprintf(&bf[offset], LBFSZ - offset, "Character devices:\n");
	if (offset >= LBFSZ)
		goto out;

	mutex_enter(&device_lock);
	for (i = 0; i < max_devsw_convs; i++) {
		if ((devsw_conv[i].d_name == NULL) || 
		    (devsw_conv[i].d_cmajor == -1))
			continue;

		offset += snprintf(&bf[offset], LBFSZ - offset, 
		    "%3d %s\n", devsw_conv[i].d_cmajor, devsw_conv[i].d_name);
		if (offset >= LBFSZ) {
			mutex_exit(&device_lock);
			goto out;
		}
	}

	offset += snprintf(&bf[offset], LBFSZ - offset, "\nBlock devices:\n");
	if (offset >= LBFSZ) {
		mutex_exit(&device_lock);
		goto out;
	}

	for (i = 0; i < max_devsw_convs; i++) {
		if ((devsw_conv[i].d_name == NULL) || 
		    (devsw_conv[i].d_bmajor == -1))
			continue;

		offset += snprintf(&bf[offset], LBFSZ - offset, 
		    "%3d %s\n", devsw_conv[i].d_bmajor, devsw_conv[i].d_name);
		if (offset >= LBFSZ) {
			mutex_exit(&device_lock);
			goto out;
		}
	}
	mutex_exit(&device_lock);

	error = uiomove_frombuf(bf, offset, uio);
out:
	free(bf, M_TEMP);
	return error;
}

/* The threads that run or could, that wait for I/O, and all of them. */
static void
procfs_count_lwps(int *running, int *blocked, int *total)
{
	struct lwp *l;

	*running = *blocked = *total = 0;
	mutex_enter(&proc_lock);
	LIST_FOREACH(l, &alllwp, l_list) {
		if ((l->l_flag & LW_IDLE) != 0)
			continue;
		++*total;
		switch (l->l_stat) {
		case LSRUN:
		case LSONPROC:
			++*running;
			break;
		case LSSLEEP:
			if ((l->l_flag & (LW_SINTR | LW_SYSTEM)) == 0)
				++*blocked;
			break;
		}
	}
	mutex_exit(&proc_lock);
}

/* Clock ticks of the processor time counters, as Linux's hundredths. */
static uint64_t
procfs_userhz(uint64_t ticks)
{
	const int freq = stathz != 0 ? stathz : hz;

	return freq == 100 ? ticks : ticks * 100 / freq;
}

/* user nice system idle iowait irq softirq steal guest guest_nice */
#define	LINUX_NCPUTIME	10

static int
procfs_cputime_line(char *bf, int size, int len, const char *name,
    const uint64_t *t)
{
	int i;

	len += snprintf(bf + len, size - len, "%s", name);
	for (i = 0; i < LINUX_NCPUTIME; i++)
		len += snprintf(bf + len, size - len, " %" PRIu64, t[i]);
	return len + snprintf(bf + len, size - len, "\n");
}

/*
 * Linux compatible /proc/stat. Only active when the -o linux
 * mountflag is used.
 */
int
procfs_docpustat(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	uint64_t (*times)[LINUX_NCPUTIME], sum[LINUX_NCPUTIME] = { 0 };
	struct cpu_info *ci;
	CPU_INFO_ITERATOR cii;
	struct timeval btv;
	int running, blocked, total;
	int error, len, size, i, c;
	char name[16];
	char *bf;

	size = 512 + (ncpu + 1) * (sizeof(name) + LINUX_NCPUTIME * 21);
	bf = kmem_alloc(size, KM_SLEEP);
	times = kmem_zalloc(ncpu * sizeof(*times), KM_SLEEP);

	i = 0;
	for (CPU_INFO_FOREACH(cii, ci)) {
		const uint64_t *cp = ci->ci_schedstate.spc_cp_time;

		if (i == ncpu)
			break;
		times[i][0] = procfs_userhz(cp[CP_USER]);
		times[i][1] = procfs_userhz(cp[CP_NICE]);
		times[i][2] = procfs_userhz(cp[CP_SYS]);
		times[i][3] = procfs_userhz(clockintr_cp_idle(ci));
		times[i][5] = procfs_userhz(cp[CP_INTR]);
		for (c = 0; c < LINUX_NCPUTIME; c++)
			sum[c] += times[i][c];
		i++;
	}

	len = procfs_cputime_line(bf, size, 0, "cpu ", sum);
	for (c = 0; c < i; c++) {
		snprintf(name, sizeof(name), "cpu%d", c);
		len = procfs_cputime_line(bf, size, len, name, times[c]);
	}

	cpu_count_sync(false);
	getmicroboottime(&btv);
	procfs_count_lwps(&running, &blocked, &total);

	len += snprintf(bf + len, size - len,
	    "intr %" PRId64 "\n"
	    "ctxt %" PRId64 "\n"
	    "btime %" PRId64 "\n"
	    "processes %" PRId64 "\n"
	    "procs_running %d\n"
	    "procs_blocked %d\n"
	    "softirq %" PRId64 "\n",
	    cpu_count_get(CPU_COUNT_NINTR),
	    cpu_count_get(CPU_COUNT_NSWTCH),
	    (int64_t)btv.tv_sec,
	    cpu_count_get(CPU_COUNT_FORKS),
	    running, blocked,
	    cpu_count_get(CPU_COUNT_NSOFT));

	error = uiomove_frombuf(bf, len, uio);
	kmem_free(times, ncpu * sizeof(*times));
	kmem_free(bf, size);
	return error;
}

/*
 * Linux compatible /proc/vmstat. Only active when the -o linux
 * mountflag is used.
 */
int
procfs_dovmstat(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	struct io_stats *io;
	uint64_t rbytes = 0, wbytes = 0;
	long freepg, anonpg, filepg;
	int error, len;
	char *bf;

	rw_enter(&iostatlist_lock, RW_READER);
	TAILQ_FOREACH(io, &iostatlist, io_link) {
		if (io->io_type != IOSTAT_DISK)
			continue;
		rbytes += io->io_rbytes;
		wbytes += io->io_wbytes;
	}
	rw_exit(&iostatlist_lock);

	freepg = (long)uvm_availmem(true);
	anonpg = (long)(cpu_count_get(CPU_COUNT_ANONCLEAN) +
	    cpu_count_get(CPU_COUNT_ANONDIRTY) +
	    cpu_count_get(CPU_COUNT_ANONUNKNOWN));
	filepg = (long)(cpu_count_get(CPU_COUNT_FILECLEAN) +
	    cpu_count_get(CPU_COUNT_FILEDIRTY) +
	    cpu_count_get(CPU_COUNT_FILEUNKNOWN));

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);
	/* pgpg counts are in kB, pswp counts in pages. */
	len = snprintf(bf, LBFSZ,
	    "nr_free_pages %ld\n"
	    "nr_anon_pages %ld\n"
	    "nr_file_pages %ld\n"
	    "pgpgin %" PRIu64 "\n"
	    "pgpgout %" PRIu64 "\n"
	    "pswpin 0\n"
	    "pswpout %d\n"
	    "pgfault %" PRId64 "\n",
	    freepg, MAX(0, anonpg), MAX(0, filepg),
	    rbytes / 1024, wbytes / 1024,
	    uvmexp.pgswapout,
	    cpu_count_get(CPU_COUNT_NFAULT));

	error = uiomove_frombuf(bf, len, uio);
	free(bf, M_TEMP);
	return error;
}

/*
 * Linux compatible /proc/loadavg. Only active when the -o linux
 * mountflag is used.
 */
int
procfs_doloadavg(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	char	*bf;
	int 	 error;
	int 	 len;
	int	 running, blocked, total;

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	procfs_count_lwps(&running, &blocked, &total);
	averunnable.fscale = FSCALE;
	len = snprintf(bf, LBFSZ,
	        "%d.%02d %d.%02d %d.%02d %d/%d %d\n",
		(int)(averunnable.ldavg[0] / averunnable.fscale),
		(int)(averunnable.ldavg[0] * 100 / averunnable.fscale % 100),
		(int)(averunnable.ldavg[1] / averunnable.fscale),
		(int)(averunnable.ldavg[1] * 100 / averunnable.fscale % 100),
		(int)(averunnable.ldavg[2] / averunnable.fscale),
		(int)(averunnable.ldavg[2] * 100 / averunnable.fscale % 100),
		running, total,
		30000);		/* XXX last pid */

	error = uiomove_frombuf(bf, len, uio);
	free(bf, M_TEMP);
	return error;
}

/*
 * Linux compatible /proc/<pid>/statm. Only active when the -o linux
 * mountflag is used.
 */
/*
 * The memory of a process to report, or NULL for a zombie, whose p_vmspace
 * is the kernel's, and for one that is on its way out.
 */
static struct vmspace *
procfs_linux_vm(struct proc *p)
{
	struct vmspace *vm;

	if (p->p_stat == SZOMB || proc_vmspace_getref(p, &vm) != 0)
		return NULL;
	return vm;
}

int
procfs_do_pid_statm(struct lwp *curl, struct lwp *l,
    struct pfsnode *pfs, struct uio *uio)
{
	struct vmspace	*vm;
	struct proc	*p = l->l_proc;
	char		*bf;
	int	 	 error;
	int	 	 len;
	struct kinfo_proc2 ki;

	vm = procfs_linux_vm(p);

	mutex_enter(&proc_lock);
	mutex_enter(p->p_lock);
	memset(&ki, 0, sizeof(ki));
	fill_kproc2(p, &ki, vm == NULL, false);
	mutex_exit(p->p_lock);
	mutex_exit(&proc_lock);

	if (vm != NULL)
		uvmspace_free(vm);

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);
	/* All in pages.  Which resident pages are shared is not counted. */
	len = snprintf(bf, LBFSZ,
	        "%lu %lu %lu %lu %lu %lu %lu\n",
		(unsigned long)ki.p_vm_msize,	/* size */
		(unsigned long)ki.p_vm_rssize,	/* resident */
		0UL,				/* shared */
		(unsigned long)ki.p_vm_tsize,	/* text */
		0UL,				/* library (unused) */
		(unsigned long)(ki.p_vm_dsize + ki.p_vm_ssize),	/* data+stack */
		0UL);				/* dirty (unused) */

	error = uiomove_frombuf(bf, len, uio);
	free(bf, M_TEMP);
	return error;
}

#define UTIME2TICKS(s,u)	(((uint64_t)(s) * 1000000 + (u)) / 10000)

/* The letter and the word for what a process is doing, as Linux has them. */
static const char *
procfs_linux_state(const struct proc *p, const struct lwp *l)
{

	if (p->p_stat == SZOMB)
		return "Z (zombie)";
	if (p->p_stat == SSTOP)
		return "T (stopped)";
	switch (l->l_stat) {
	case LSSTOP:
	case LSSUSPENDED:
		return "T (stopped)";
	case LSSLEEP:
		return (l->l_flag & LW_SINTR) != 0 ?
		    "S (sleeping)" : "D (disk sleep)";
	case LSZOMB:
		return "Z (zombie)";
	default:
		return "R (running)";
	}
}

#ifdef LINUX_SIGHUP
static const int procfs_linux_signo[] = {
#include <compat/linux/common/linux_signo.inc>
};
#endif

/*
 * Linux's number of a native signal, 0 if it has none.  A port without
 * Linux emulation has only its own numbers to give.
 */
static int
procfs_linux_signal(int sig)
{

#ifdef LINUX_SIGHUP
	if (sig > 0 && sig < (int)__arraycount(procfs_linux_signo))
		return procfs_linux_signo[sig];
	return 0;
#else
	return sig;
#endif
}

/* A set of native signals as Linux's 64 bits. */
static uint64_t
procfs_linux_sigset(const sigset_t *set)
{
	uint64_t mask = 0;
	int sig, lsig;

	for (sig = 1; sig < NSIG; sig++) {
		lsig = procfs_linux_signal(sig);
		if (lsig != 0 && sigismember(set, sig))
			mask |= UINT64_C(1) << (lsig - 1);
	}
	return mask;
}

/*
 * The signals that are ignored and caught by choice.  ps_sigignore also has
 * those that are ignored by default, which Linux does not list.
 */
static void
procfs_linux_dispositions(struct proc *p, uint64_t *ignored, uint64_t *caught)
{
	sigset_t ign, cat;
	int sig;

	KASSERT(mutex_owned(p->p_lock));

	sigemptyset(&ign);
	sigemptyset(&cat);
	/* A zombie's handlers are gone. */
	for (sig = 1; p->p_stat != SZOMB && sig < NSIG; sig++) {
		if (SIGACTION(p, sig).sa_handler == SIG_IGN)
			sigaddset(&ign, sig);
		else if (SIGACTION(p, sig).sa_handler != SIG_DFL)
			sigaddset(&cat, sig);
	}
	*ignored = procfs_linux_sigset(&ign);
	*caught = procfs_linux_sigset(&cat);
}

/*
 * Linux compatible /proc/<pid>/stat. Only active when the -o linux
 * mountflag is used.
 */
int
procfs_do_pid_stat(struct lwp *curl, struct lwp *l,
    struct pfsnode *pfs, struct uio *uio)
{
	char *bf;
	struct proc *p = l->l_proc;
	int len;
	struct rusage *cru = &p->p_stats->p_cru;
	unsigned long stext = 0, etext = 0, sstack = 0;
	struct timeval boot, start;
	struct vmspace	*vm;
	struct kinfo_proc2 ki;
	uint64_t ignored, caught, pending, blocked, started;
	const char *state;
	int error, nice, priority, rtprio, code = 0;

	vm = procfs_linux_vm(p);

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	if (vm != NULL)
		get_proc_size_info(p, &vm->vm_map, &stext, &etext, &sstack);
	getmicroboottime(&boot);

	mutex_enter(&proc_lock);
	mutex_enter(p->p_lock);

	memset(&ki, 0, sizeof(ki));
	fill_kproc2(p, &ki, vm == NULL, false);
	if (vm == NULL) {
		/* fill_kproc2() leaves these out then. */
		struct rusage ru = p->p_stats->p_ru;

		ruadd(&ru, &l->l_ru);
		ki.p_uutime_sec = ru.ru_utime.tv_sec;
		ki.p_uutime_usec = ru.ru_utime.tv_usec;
		ki.p_ustime_sec = ru.ru_stime.tv_sec;
		ki.p_ustime_usec = ru.ru_stime.tv_usec;
		ki.p_uru_minflt = ru.ru_minflt;
		ki.p_uru_majflt = ru.ru_majflt;
		ki.p_uru_nvcsw = ru.ru_nvcsw;
		ki.p_uru_nivcsw = ru.ru_nivcsw;
	}
	if (p->p_stat == SZOMB) {
		/* As wait4(2) will give it. */
		if (p->p_xsig != 0)
			code = procfs_linux_signal(p->p_xsig) |
			    ((p->p_sflag & PS_COREDUMP) != 0 ? WCOREFLAG : 0);
		else
			code = W_EXITCODE(p->p_xexit, 0);
	}

	/* When it began, in ticks since the system did. */
	timersub(&p->p_stats->p_start, &boot, &start);
	started = start.tv_sec < 0 ? 0 :
	    UTIME2TICKS(start.tv_sec, start.tv_usec);

	nice = p->p_nice - NZERO;
	priority = 20 + nice;
	rtprio = 0;
	if (l->l_class != SCHED_OTHER && l->l_priority >= PRI_USER_RT) {
		rtprio = l->l_priority - PRI_USER_RT;
		priority = -1 - rtprio;
	}
	state = procfs_linux_state(p, l);
	procfs_linux_dispositions(p, &ignored, &caught);
	pending = procfs_linux_sigset(&l->l_sigpend.sp_set);
	blocked = procfs_linux_sigset(&l->l_sigmask);

	len = snprintf(bf, LBFSZ,
	    "%d (%s) %c %d %d %d %u %d "	/* 1-8 */
	    "%u "				/* 9 */
	    "%"PRIu64" %lu %"PRIu64" %lu "	/* 10-13 */
	    "%"PRIu64" %"PRIu64" %"PRIu64" %"PRIu64" "	/* 14-17 */
	    "%d %d %"PRIu64" 0 %"PRIu64" "	/* 18-22 */
	    "%lu %lu %"PRIu64" "		/* 23-25 */
	    "%lu %lu %lu 0 0 "			/* 26-30 */
	    "%"PRIu64" %"PRIu64" %"PRIu64" %"PRIu64" "	/* 31-34 */
	    "%"PRIu64" %"PRIu64" %"PRIu64" "	/* 35-37 */
	    "%d %"PRIu64" %d %d "		/* 38-41 */
	    "0 0 0 0 0 0 0 0 0 0 %u\n",	/* 42-52 */

	    ki.p_pid,						/* 1 pid */
	    ki.p_comm,						/* 2 tcomm */
	    state[0],						/* 3 state */
	    ki.p_ppid,						/* 4 ppid */
	    ki.p__pgid,						/* 5 pgrp */
	    ki.p_sid,						/* 6 sid */
	    (ki.p_tdev != (uint32_t)NODEV) ? ki.p_tdev : 0,	/* 7 tty_nr */
	    ki.p_tpgid,						/* 8 tty_pgrp */

	    ki.p_flag,						/* 9 flags */

	    ki.p_uru_minflt,					/* 10 min_flt */
	    cru->ru_minflt,
	    ki.p_uru_majflt,					/* 12 maj_flt */
	    cru->ru_majflt,
	    UTIME2TICKS(ki.p_uutime_sec, ki.p_uutime_usec),	/* 14 utime */
	    UTIME2TICKS(ki.p_ustime_sec, ki.p_ustime_usec),	/* 15 stime */
	    UTIME2TICKS(cru->ru_utime.tv_sec, cru->ru_utime.tv_usec), /* 16 cutime */
	    UTIME2TICKS(cru->ru_stime.tv_sec, cru->ru_stime.tv_usec), /* 17 cstime */

	    priority,						/* 18 priority */
	    nice,						/* 19 nice */
	    ki.p_nlwps,						/* 20 num_threads */
	    started,						/* 22 start_time */
	    (unsigned long)PGTOB(ki.p_vm_msize),		/* 23 vsize */
	    (unsigned long)ki.p_vm_rssize,			/* 24 rss */
	    p->p_rlimit[RLIMIT_RSS].rlim_cur,			/* 25 rsslim */

	    stext,						/* 26 start_code */
	    etext,						/* 27 end_code */
	    sstack,						/* 28 start_stack */

	    pending,						/* 31 pending */
	    blocked,						/* 32 blocked */
	    ignored,						/* 33 sigign */
	    caught,						/* 34 sigcatch */

	    ki.p_wchan,						/* 35 wchan */
	    ki.p_uru_nvcsw,
	    ki.p_uru_nivcsw,
	    procfs_linux_signal(ki.p_exitsig),			/* 38 exit_signal */
	    ki.p_cpuid,						/* 39 task_cpu */
	    rtprio,						/* 40 rt_priority */
	    l->l_class,						/* 41 policy */
	    (unsigned)code);					/* 52 exit_code */

	mutex_exit(p->p_lock);
	mutex_exit(&proc_lock);

	if (vm != NULL)
		uvmspace_free(vm);

	error = uiomove_frombuf(bf, len, uio);
	free(bf, M_TEMP);
	return error;
}

/*
 * /proc/<pid>/status as Linux programs know it.
 */
int
procfs_do_pid_status_linux(struct lwp *l, struct uio *uio)
{
	struct proc *p = l->l_proc;
	struct kinfo_proc2 ki;
	struct vmspace *vm;
	uint64_t ignored, caught;
	kauth_cred_t cr;
	const char *state;
	uint16_t i, ngroups;
	int error, len;
	char *bf;

	vm = procfs_linux_vm(p);

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	mutex_enter(&proc_lock);
	mutex_enter(p->p_lock);

	memset(&ki, 0, sizeof(ki));
	fill_kproc2(p, &ki, vm == NULL, false);
	cr = p->p_cred;
	state = procfs_linux_state(p, l);
	procfs_linux_dispositions(p, &ignored, &caught);

#define	ADD(...) do {							\
	if (len < LBFSZ)						\
		len += snprintf(bf + len, LBFSZ - len, __VA_ARGS__);	\
} while (0)
	len = 0;
	ADD("Name:\t%s\n", p->p_comm);
	if (p->p_stat != SZOMB)
		ADD("Umask:\t%04o\n", (unsigned)p->p_cwdi->cwdi_cmask);
	ADD("State:\t%s\n", state);
	ADD("Tgid:\t%d\n", p->p_pid);
	ADD("Pid:\t%d\n", p->p_pid);
	ADD("PPid:\t%d\n", p->p_ppid);
	ADD("TracerPid:\t%d\n", 0);
	ADD("Uid:\t%u\t%u\t%u\t%u\n", kauth_cred_getuid(cr),
	    kauth_cred_geteuid(cr), kauth_cred_getsvuid(cr),
	    kauth_cred_geteuid(cr));
	ADD("Gid:\t%u\t%u\t%u\t%u\n", kauth_cred_getgid(cr),
	    kauth_cred_getegid(cr), kauth_cred_getsvgid(cr),
	    kauth_cred_getegid(cr));
	ADD("FDSize:\t%u\n", p->p_stat == SZOMB ? 0 :
	    atomic_load_consume(&p->p_fd->fd_dt)->dt_nfiles);
	ADD("Groups:\t");
	ngroups = kauth_cred_ngroups(cr);
	for (i = 0; i < ngroups; i++)
		ADD("%u ", kauth_cred_group(cr, i));
	ADD("\n");
	if (vm != NULL) {
		ADD("VmSize:\t%8" PRIu64 " kB\n",
		    (uint64_t)PGTOKB(ki.p_vm_msize));
		ADD("VmRSS:\t%8" PRIu64 " kB\n",
		    (uint64_t)PGTOKB(ki.p_vm_rssize));
		ADD("VmData:\t%8" PRIu64 " kB\n",
		    (uint64_t)PGTOKB(ki.p_vm_dsize));
		ADD("VmStk:\t%8" PRIu64 " kB\n",
		    (uint64_t)PGTOKB(ki.p_vm_ssize));
		ADD("VmExe:\t%8" PRIu64 " kB\n",
		    (uint64_t)PGTOKB(ki.p_vm_tsize));
	}
	ADD("Threads:\t%d\n", p->p_nlwps);
	ADD("SigPnd:\t%016" PRIx64 "\n",
	    procfs_linux_sigset(&l->l_sigpend.sp_set));
	ADD("ShdPnd:\t%016" PRIx64 "\n",
	    procfs_linux_sigset(&p->p_sigpend.sp_set));
	ADD("SigBlk:\t%016" PRIx64 "\n",
	    procfs_linux_sigset(&l->l_sigmask));
	ADD("SigIgn:\t%016" PRIx64 "\n", ignored);
	ADD("SigCgt:\t%016" PRIx64 "\n", caught);
	ADD("voluntary_ctxt_switches:\t%" PRIu64 "\n",
	    (uint64_t)ki.p_uru_nvcsw);
	ADD("nonvoluntary_ctxt_switches:\t%" PRIu64 "\n",
	    (uint64_t)ki.p_uru_nivcsw);
#undef ADD

	mutex_exit(p->p_lock);
	mutex_exit(&proc_lock);

	if (vm != NULL)
		uvmspace_free(vm);

	error = uiomove_frombuf(bf, MIN(len, LBFSZ - 1), uio);
	free(bf, M_TEMP);
	return error;
}

int
procfs_docpuinfo(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	size_t len = LBFSZ;
	char *bf = NULL;
	int error;

	do {
		if (bf)
			free(bf, M_TEMP);
		bf = malloc(len, M_TEMP, M_WAITOK);
	} while (procfs_getcpuinfstr(bf, &len) < 0);

	if (len == 0) {
		error = 0;
		goto done;
	}

	error = uiomove_frombuf(bf, len, uio);
done:
	free(bf, M_TEMP);
	return error;
}

int
procfs_douptime(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	char *bf;
	int len;
	struct timeval runtime;
	u_int64_t idle;
	int error = 0;

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	microuptime(&runtime);
	idle = clockintr_cp_idle(curcpu());
	len = snprintf(bf, LBFSZ,
	    "%lld.%02lu %" PRIu64 ".%02" PRIu64 "\n",
	    (long long)runtime.tv_sec, (long)runtime.tv_usec / 10000,
	    idle / hz, (((idle % hz) * 100) / hz) % 100);

	if (len == 0)
		goto out;

	error = uiomove_frombuf(bf, len, uio);
out:
	free(bf, M_TEMP);
	return error;
}

static int
procfs_format_sfs(char **mtab, size_t *mlen, char *buf, size_t blen,
    const struct statvfs *sfs, struct lwp *curl, int suser)
{
	const char *fsname;

	/* Linux uses different names for some filesystems */
	fsname = sfs->f_fstypename;
	if (strcmp(fsname, "procfs") == 0)
		fsname = "proc";
	else if (strcmp(fsname, "ext2fs") == 0)
		fsname = "ext2";

	blen = snprintf(buf, blen, "%s %s %s %s%s%s%s%s%s 0 0\n",
	    sfs->f_mntfromname, sfs->f_mntonname, fsname,
	    (sfs->f_flag & ST_RDONLY) ? "ro" : "rw",
	    (sfs->f_flag & ST_NOSUID) ? ",nosuid" : "",
	    (sfs->f_flag & ST_NOEXEC) ? ",noexec" : "",
	    (sfs->f_flag & ST_NODEV) ? ",nodev" : "",
	    (sfs->f_flag & ST_SYNCHRONOUS) ? ",sync" : "",
	    (sfs->f_flag & ST_NOATIME) ? ",noatime" : "");

	*mtab = realloc(*mtab, *mlen + blen, M_TEMP, M_WAITOK);
	memcpy(*mtab + *mlen, buf, blen);
	*mlen += blen;
	return sfs->f_mntonname[0] == '/' && sfs->f_mntonname[1] == '\0';
}

int
procfs_domounts(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	char *bf, *mtab = NULL;
	size_t mtabsz = 0;
	mount_iterator_t *iter;
	struct mount *mp;
	int error = 0, root = 0;
	struct cwdinfo *cwdi = curl->l_proc->p_cwdi;
	struct statvfs *sfs;

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	sfs = malloc(sizeof(*sfs), M_TEMP, M_WAITOK);
	mountlist_iterator_init(&iter);
	while ((mp = mountlist_iterator_next(iter)) != NULL) {
		if ((error = dostatvfs(mp, sfs, curl, MNT_WAIT, 0)) == 0)
			root |= procfs_format_sfs(&mtab, &mtabsz, bf, LBFSZ,
			    sfs, curl, 0);
	}
	mountlist_iterator_destroy(iter);
	free(sfs, M_TEMP);

	/*
	 * If we are inside a chroot that is not itself a mount point,
	 * fake a root entry.
	 */
	if (!root && cwdi->cwdi_rdir)
		(void)procfs_format_sfs(&mtab, &mtabsz, bf, LBFSZ,
		    &cwdi->cwdi_rdir->v_mount->mnt_stat, curl, 1);

	free(bf, M_TEMP);

	if (mtabsz > 0) {
		error = uiomove_frombuf(mtab, mtabsz, uio);
		free(mtab, M_TEMP);
	}

	return error;
}

/*
 * Linux compatible /proc/version. Only active when the -o linux
 * mountflag is used.
 */
int
procfs_doversion(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	char *bf;
	char lostype[20], losrelease[20], lversion[80];
	const char *postype, *posrelease, *pversion;
	const char *emulname = curlwp->l_proc->p_emul->e_name;
	int len;
	int error = 0;
	int nm[4];
	size_t buflen;

	CTASSERT(EMUL_LINUX_KERN_OSTYPE == EMUL_LINUX32_KERN_OSTYPE);
	CTASSERT(EMUL_LINUX_KERN_OSRELEASE == EMUL_LINUX32_KERN_OSRELEASE);
	CTASSERT(EMUL_LINUX_KERN_VERSION == EMUL_LINUX32_KERN_VERSION);

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	sysctl_lock(false);

	if (strncmp(emulname, "linux", 5) == 0) {
		/*
		 * Lookup the emulation ostype, osrelease, and version.
		 * Since compat_linux and compat_linux32 can be built as
		 * modules, we use sysctl to obtain the values instead of
		 * using the symbols directly.
		 */

		if (strcmp(emulname, "linux32") == 0) {
			nm[0] = CTL_EMUL;
			nm[1] = EMUL_LINUX32;
			nm[2] = EMUL_LINUX32_KERN;
		} else {
			nm[0] = CTL_EMUL;
			nm[1] = EMUL_LINUX;
			nm[2] = EMUL_LINUX_KERN;
		}

		nm[3] = EMUL_LINUX_KERN_OSTYPE;
		buflen = sizeof(lostype);
		error = sysctl_dispatch(nm, __arraycount(nm),
		    lostype, &buflen,
		    NULL, 0, NULL, NULL, NULL);
		if (error)
			goto out;

		nm[3] = EMUL_LINUX_KERN_OSRELEASE;
		buflen = sizeof(losrelease);
		error = sysctl_dispatch(nm, __arraycount(nm),
		    losrelease, &buflen,
		    NULL, 0, NULL, NULL, NULL);
		if (error)
			goto out;

		nm[3] = EMUL_LINUX_KERN_VERSION;
		buflen = sizeof(lversion);
		error = sysctl_dispatch(nm, __arraycount(nm),
		    lversion, &buflen,
		    NULL, 0, NULL, NULL, NULL);
		if (error)
			goto out;

		postype = lostype;
		posrelease = losrelease;
		pversion = lversion;
	} else {
		postype = ostype;
		posrelease = osrelease;
		strlcpy(lversion, version, sizeof(lversion));
		if (strchr(lversion, '\n'))
			*strchr(lversion, '\n') = '\0';
		pversion = lversion;
	}

	len = snprintf(bf, LBFSZ,
		"%s version %s (%s@localhost) (gcc version %s) %s\n",
		postype, posrelease, emulname,
#ifdef __VERSION__
		__VERSION__,
#else
		"unknown",
#endif
		pversion);

	if (len == 0)
		goto out;

	error = uiomove_frombuf(bf, len, uio);
out:
	free(bf, M_TEMP);
	sysctl_unlock();
	return error;
}

int
procfs_dosysvipc_msg(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	char *bf;
	int offset = 0;
	int error = EFBIG;

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	offset += snprintf(bf, LBFSZ,
	    "%10s %10s %4s  %10s %10s %5s %5s %5s %5s %5s %5s %10s %10s %10s\n",
	    "key", "msqid", "perms", "cbytes", "qnum", "lspid", "lrpid",
	    "uid", "gid", "cuid", "cgid", "stime", "rtime", "ctime");
	if (offset >= LBFSZ)
		goto out;

#ifdef SYSVMSG
	for (int id = 0; id < msginfo.msgmni; id++)
		if (msqs[id].msq_u.msg_qbytes > 0) {
			offset += snprintf(&bf[offset], LBFSZ - offset,
			    "%10d %10d  %4o  %10zu %10lu %5u %5u %5u %5u %5u %5u %10lld %10lld %10lld\n",
			    (int) msqs[id].msq_u.msg_perm._key,
			    IXSEQ_TO_IPCID(id, msqs[id].msq_u.msg_perm),
			    msqs[id].msq_u.msg_perm.mode,
			    msqs[id].msq_u._msg_cbytes,
			    msqs[id].msq_u.msg_qnum,
			    msqs[id].msq_u.msg_lspid,
			    msqs[id].msq_u.msg_lrpid,
			    msqs[id].msq_u.msg_perm.uid,
			    msqs[id].msq_u.msg_perm.gid,
			    msqs[id].msq_u.msg_perm.cuid,
			    msqs[id].msq_u.msg_perm.cgid,
			    (long long)msqs[id].msq_u.msg_stime,
			    (long long)msqs[id].msq_u.msg_rtime,
			    (long long)msqs[id].msq_u.msg_ctime);
			if (offset >= LBFSZ)
				goto out;
		}
#endif

	error = uiomove_frombuf(bf, offset, uio);
out:
	free(bf, M_TEMP);
	return error;
}

int
procfs_dosysvipc_sem(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	char *bf;
	int offset = 0;
	int error = EFBIG;

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	offset += snprintf(bf, LBFSZ,
	    "%10s %10s %4s %10s %5s %5s %5s %5s %10s %10s\n",
	    "key", "semid", "perms", "nsems", "uid", "gid", "cuid", "cgid",
	    "otime", "ctime");
	if (offset >= LBFSZ)
		goto out;

#ifdef SYSVSEM
	for (int id = 0; id < seminfo.semmni; id++)
		if ((sema[id].sem_perm.mode & SEM_ALLOC) != 0) {
			offset += snprintf(&bf[offset], LBFSZ - offset,
			    "%10d %10d  %4o %10u %5u %5u %5u %5u %10lld %10lld\n",
			    (int) sema[id].sem_perm._key,
			    IXSEQ_TO_IPCID(id, sema[id].sem_perm),
			    sema[id].sem_perm.mode,
			    sema[id].sem_nsems,
			    sema[id].sem_perm.uid,
			    sema[id].sem_perm.gid,
			    sema[id].sem_perm.cuid,
			    sema[id].sem_perm.cgid,
			    (long long)sema[id].sem_otime,
			    (long long)sema[id].sem_ctime);
			if (offset >= LBFSZ)
				goto out;
		}
#endif

	error = uiomove_frombuf(bf, offset, uio);
out:
	free(bf, M_TEMP);
	return error;
}

int
procfs_dosysvipc_shm(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	char *bf;
	int offset = 0;
	int error = EFBIG;

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);

	offset += snprintf(bf, LBFSZ,
	    "%10s %10s %s %21s %5s %5s %5s %5s %5s %5s %5s %10s %10s %10s %21s %21s\n",
	    "key", "shmid", "perms", "size", "cpid", "lpid", "nattch", "uid",
	    "gid", "cuid", "cgid", "atime", "dtime", "ctime", "rss", "swap");
	if (offset >= LBFSZ)
		goto out;

#ifdef SYSVSHM
	for (unsigned int id = 0; id < shminfo.shmmni; id++)
		if ((shmsegs[id].shm_perm.mode & SHMSEG_ALLOCATED) != 0) {
			offset += snprintf(&bf[offset], LBFSZ - offset,
			    "%10d %10d  %4o %21zu %5u %5u  %5u %5u %5u %5u %5u %10lld %10lld %10lld %21d %21d\n",
			    (int) shmsegs[id].shm_perm._key,
			    IXSEQ_TO_IPCID(id, shmsegs[id].shm_perm),
			    shmsegs[id].shm_perm.mode,
			    shmsegs[id].shm_segsz,
			    shmsegs[id].shm_cpid,
			    shmsegs[id].shm_lpid,
			    shmsegs[id].shm_nattch,
			    shmsegs[id].shm_perm.uid,
			    shmsegs[id].shm_perm.gid,
			    shmsegs[id].shm_perm.cuid,
			    shmsegs[id].shm_perm.cgid,
			    (long long)shmsegs[id].shm_atime,
			    (long long)shmsegs[id].shm_dtime,
			    (long long)shmsegs[id].shm_ctime,
			    0, 0);	/* XXX rss & swp are not supported */
			if (offset >= LBFSZ)
				goto out;
		}
#endif

	error = uiomove_frombuf(bf, offset, uio);
out:
	free(bf, M_TEMP);
	return error;
}

#ifdef MQUEUE
#define print_uint(value, uio) PFS_print_uint(value, uio);

static int
PFS_print_uint(unsigned int value, struct uio *uio)
{
	char *bf;
	int offset = 0;
	int error = EFBIG;

	bf = malloc(LBFSZ, M_TEMP, M_WAITOK);
	offset += snprintf(bf, LBFSZ, "%u\n", value);
	if (offset >= LBFSZ)
		goto out;

	error = uiomove_frombuf(bf, offset, uio);
out:
	free(bf, M_TEMP);
	return error;
}
#else

#define print_uint(value, uio) EINVAL

#endif

int
procfs_domq_msg_def(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	return print_uint(mq_def_maxmsg, uio);
}

int
procfs_domq_msg_max(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	return print_uint(mq_max_maxmsg, uio);
}

int
procfs_domq_siz_def(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	return print_uint(MQ_DEF_MSGSIZE, uio);
}

int
procfs_domq_siz_max(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	return print_uint(mq_max_msgsize, uio);
}

int
procfs_domq_qmax(struct lwp *curl, struct proc *p,
    struct pfsnode *pfs, struct uio *uio)
{
	return print_uint(mq_open_max, uio);
}

/*
 * The files of /proc/sys/kernel that programs ask for, and the random
 * identifiers in /proc/sys/kernel/random.  The values are the system's own.
 */

#define	SYSFILE_SIZE	(MAXHOSTNAMELEN + 2)
#define	UUID_TEXT_LEN	36

/* The ostype or osrelease that the reading program sees with uname(2). */
static int
sysfile_emul(int which, char *bf, size_t len)
{
	const bool linux32 =
	    strcmp(curlwp->l_proc->p_emul->e_name, "linux32") == 0;
	const bool linuxemul =
	    strncmp(curlwp->l_proc->p_emul->e_name, "linux", 5) == 0;
	char value[MAXHOSTNAMELEN];
	size_t buflen = sizeof(value);
	int nm[4], error;

	if (!linuxemul) {
		snprintf(bf, len, "%s\n",
		    which == EMUL_LINUX_KERN_OSTYPE ? ostype : osrelease);
		return 0;
	}
	nm[0] = CTL_EMUL;
	nm[1] = linux32 ? EMUL_LINUX32 : EMUL_LINUX;
	nm[2] = linux32 ? EMUL_LINUX32_KERN : EMUL_LINUX_KERN;
	nm[3] = which;
	sysctl_lock(false);
	error = sysctl_dispatch(nm, __arraycount(nm), value, &buflen,
	    NULL, 0, NULL, NULL, NULL);
	sysctl_unlock();
	if (error == 0)
		snprintf(bf, len, "%s\n", value);
	return error;
}

static int
sysfile_ostype(char *bf, size_t len)
{

	return sysfile_emul(EMUL_LINUX_KERN_OSTYPE, bf, len);
}

static int
sysfile_osrelease(char *bf, size_t len)
{

	return sysfile_emul(EMUL_LINUX_KERN_OSRELEASE, bf, len);
}

static int
sysfile_hostname(char *bf, size_t len)
{

	snprintf(bf, len, "%s\n", hostname);
	return 0;
}

static int
sysfile_domainname(char *bf, size_t len)
{

	snprintf(bf, len, "%s\n", domainname);
	return 0;
}

static int
sysfile_pid_max(char *bf, size_t len)
{

	snprintf(bf, len, "%d\n", PID_MAX + 1);
	return 0;
}

static int
sysfile_threads_max(char *bf, size_t len)
{

	snprintf(bf, len, "%d\n", maxlwp);
	return 0;
}

static int
sysfile_ngroups_max(char *bf, size_t len)
{

	snprintf(bf, len, "%d\n", NGROUPS_MAX);
	return 0;
}

static int
sysfile_cap_last_cap(char *bf, size_t len)
{

	snprintf(bf, len, "%d\n", LINUX_CAP_LAST_CAP);
	return 0;
}

/* A random UUID: version 4 of RFC 9562. */
static void
sysfile_format_uuid(char *bf, size_t len, const uint8_t *id)
{
	uint8_t u[16];

	memcpy(u, id, sizeof(u));
	u[6] = (u[6] & 0x0f) | 0x40;
	u[8] = (u[8] & 0x3f) | 0x80;
	snprintf(bf, len, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-"
	    "%02x%02x%02x%02x%02x%02x\n", u[0], u[1], u[2], u[3], u[4], u[5],
	    u[6], u[7], u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
}

static int
sysfile_uuid(char *bf, size_t len)
{
	uint8_t id[16];

	cprng_strong(kern_cprng, id, sizeof(id), 0);
	sysfile_format_uuid(bf, len, id);
	return 0;
}

static uint8_t sysfile_boot_id_bytes[16];

static int
sysfile_boot_id_init(void)
{

	cprng_strong(kern_cprng, sysfile_boot_id_bytes,
	    sizeof(sysfile_boot_id_bytes), 0);
	return 0;
}

/* One for as long as the system runs. */
static int
sysfile_boot_id(char *bf, size_t len)
{
	static ONCE_DECL(once);

	RUN_ONCE(&once, sysfile_boot_id_init);
	sysfile_format_uuid(bf, len, sysfile_boot_id_bytes);
	return 0;
}

/* What Linux says since its generator cannot run dry. */
static int
sysfile_pool_bits(char *bf, size_t len)
{

	snprintf(bf, len, "256\n");
	return 0;
}

struct sysfile {
	const char *name;
	int (*fill)(char *, size_t);
};

static const struct sysfile sysfiles_kernel[] = {
	{ "cap_last_cap",	sysfile_cap_last_cap },
	{ "domainname",		sysfile_domainname },
	{ "hostname",		sysfile_hostname },
	{ "ngroups_max",	sysfile_ngroups_max },
	{ "osrelease",		sysfile_osrelease },
	{ "ostype",		sysfile_ostype },
	{ "pid_max",		sysfile_pid_max },
	{ "threads-max",	sysfile_threads_max },
};

static const struct sysfile sysfiles_random[] = {
	{ "boot_id",		sysfile_boot_id },
	{ "entropy_avail",	sysfile_pool_bits },
	{ "poolsize",		sysfile_pool_bits },
	{ "uuid",		sysfile_uuid },
};

static const struct sysfile *
sysfile_lookup(pfstype type, int n)
{

	if (type == PFSsyskern && n >= 0 &&
	    n < (int)__arraycount(sysfiles_kernel))
		return &sysfiles_kernel[n];
	if (type == PFSsysrandom && n >= 0 &&
	    n < (int)__arraycount(sysfiles_random))
		return &sysfiles_random[n];
	return NULL;
}

const char *
procfs_sysfile_name(pfstype type, int n)
{
	const struct sysfile *sf = sysfile_lookup(type, n);

	return sf == NULL ? NULL : sf->name;
}

int
procfs_dosysfile(struct lwp *curl, struct proc *p, struct pfsnode *pfs,
    struct uio *uio)
{
	const struct sysfile *sf;
	char bf[SYSFILE_SIZE];
	int error;

	CTASSERT(SYSFILE_SIZE > UUID_TEXT_LEN + 1);

	if (uio->uio_rw != UIO_READ)
		return EPERM;
	sf = sysfile_lookup(pfs->pfs_type, pfs->pfs_fd);
	if (sf == NULL)
		return EISDIR;
	error = (*sf->fill)(bf, sizeof(bf));
	if (error != 0)
		return error;
	return uiomove_frombuf(bf, strlen(bf), uio);
}

/*
 * oom_score_adj, -1000 to 1000, as proc(5) describes it: kept for each
 * process and inherited.  Anyone who may write may raise it, and lower it
 * again to where it was last set with privilege.  Nothing here chooses a
 * process to kill by it.
 */
int
procfs_dooomadj(struct lwp *curl, struct proc *p, struct pfsnode *pfs,
    struct uio *uio)
{
	char buf[16], *cp;
	size_t len;
	int error, val;
	bool negative, privileged;

	if (uio->uio_rw == UIO_READ) {
		mutex_enter(p->p_lock);
		val = p->p_oomadj;
		mutex_exit(p->p_lock);
		len = snprintf(buf, sizeof(buf), "%d\n", val);
		return uiomove_frombuf(buf, len, uio);
	}

	/* One write has the whole number. */
	len = uio->uio_resid;
	if (len == 0 || len >= sizeof(buf))
		return EINVAL;
	if ((error = uiomove(buf, len, uio)) != 0)
		return error;
	if (buf[len - 1] == '\n')
		len--;
	buf[len] = '\0';

	cp = buf;
	negative = *cp == '-';
	if (*cp == '-' || *cp == '+')
		cp++;
	if (*cp == '\0')
		return EINVAL;
	for (val = 0; *cp != '\0'; cp++) {
		if (*cp < '0' || *cp > '9')
			return EINVAL;
		val = val * 10 + (*cp - '0');
		if (val > 1000)
			return EINVAL;
	}
	if (negative)
		val = -val;

	privileged = kauth_authorize_generic(curl->l_cred,
	    KAUTH_GENERIC_ISSUSER, NULL) == 0;

	mutex_enter(p->p_lock);
	if (val < p->p_oomadj_min && !privileged) {
		error = EACCES;
	} else {
		p->p_oomadj = val;
		if (privileged)
			p->p_oomadj_min = val;
	}
	mutex_exit(p->p_lock);
	return error;
}
