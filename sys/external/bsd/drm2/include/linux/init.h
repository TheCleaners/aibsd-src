/*	$NetBSD: init.h,v 1.4 2021/12/19 11:49:12 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_INIT_H_
#define _LINUX_INIT_H_

/*
 * NetBSD's <sys/module.h> declares its own module_init(): get it before
 * the macro below, so that including it later is harmless.
 */

#include <sys/cdefs.h>
#include <sys/stdbool.h>

#include <linux/static_init_netbsd.h>

#define	__exit			/* call at module unload time */
#define	__initconst		/* ??? */
#define	__init			/* call at module load time */
#define	__initdata
#define	__exitdata

/*
 * Init calls.  Linux runs all of a built-in kernel's initcalls by
 * level, and a loadable module's when it loads; module_exit undoes
 * them.  Here every one registers in the link set linux_initcalls, and
 * each NetBSD module that holds Linux code runs the set when it loads,
 * by level and then in link order:
 *
 *	error = LINUX_INITCALLS_RUN();
 *	LINUX_EXITCALLS_RUN();
 *
 * A loadable module's set holds only its own entries.  In a kernel with
 * everything built in, all share one set and the first module to load
 * runs them all, as Linux does; each runs once.  No module-name
 * filtering, so an entry compiled under another module's name cannot
 * be silently skipped: KBUILD_MODNAME only labels messages (tests pass
 * a name to linux_initcalls_run to simulate modules).  Statics per translation
 * unit record whether it has init calls, whether any ran and whether
 * one failed, so that module_exit runs only if there was nothing to
 * init or the inits succeeded -- the pairing Linux gets from one module per object.
 * A failed init cleans up after itself, as in Linux: its unit's exit
 * does not run.
 *
 * KBUILD_MODNAME comes from -DKBUILD_MODNAME_ID=<module> in the
 * module's CPPFLAGS (a bare token, which config(1) passes unquoted).
 */

#ifdef	KBUILD_MODNAME_ID
#define	KBUILD_MODNAME		___STRING(KBUILD_MODNAME_ID)
#endif

#define	LINUX_INITCALL_EARLY	0
#define	LINUX_INITCALL_PURE	0
#define	LINUX_INITCALL_CORE	1
#define	LINUX_INITCALL_POSTCORE	2
#define	LINUX_INITCALL_ARCH	3
#define	LINUX_INITCALL_SUBSYS	4
#define	LINUX_INITCALL_FS	5
#define	LINUX_INITCALL_DEVICE	6	/* module_init */
#define	LINUX_INITCALL_LATE	7
#define	LINUX_INITCALL_NLEVELS	8

struct linux_initcall {
	int		(*li_init)(void);	/* or NULL: an exit call */
	void		(*li_exit)(void);	/* or NULL: an init call */
	int		li_level;
	const char	*li_modname;
	bool		*li_ran;		/* this entry's init ran */
	struct linux_initcall_unit *li_unit;
	const char	*li_name;
};

/* One per translation unit with init or exit calls.  */
struct linux_initcall_unit {
	bool		liu_has_init;
	bool		liu_ran;		/* some init ran */
	bool		liu_failed;		/* an init failed */
	unsigned	liu_seq;		/* when its last init ran */
};

#define	__LINUX_INITCALL_ENTRY(fn, init, exit, level)			      \
	static struct linux_initcall_unit __linux_initcall_unit;	      \
	static bool __linux_initcall_ran_##fn;				      \
	static const struct linux_initcall __linux_initcall_##fn = {	      \
		.li_init = (init),					      \
		.li_exit = (exit),					      \
		.li_level = (level),					      \
		.li_modname = KBUILD_MODNAME,				      \
		.li_ran = &__linux_initcall_ran_##fn,			      \
		.li_unit = &__linux_initcall_unit,			      \
		.li_name = #fn,						      \
	};								      \
	__link_set_add_rodata(linux_initcalls, __linux_initcall_##fn)

#define	__define_initcall(fn, level)					      \
	__LINUX_INITCALL_ENTRY(fn, fn, NULL, level)

#define	early_initcall(fn)	__define_initcall(fn, LINUX_INITCALL_EARLY)
#define	pure_initcall(fn)	__define_initcall(fn, LINUX_INITCALL_PURE)
#define	core_initcall(fn)	__define_initcall(fn, LINUX_INITCALL_CORE)
#define	postcore_initcall(fn)	__define_initcall(fn, LINUX_INITCALL_POSTCORE)
#define	arch_initcall(fn)	__define_initcall(fn, LINUX_INITCALL_ARCH)
#define	subsys_initcall(fn)	__define_initcall(fn, LINUX_INITCALL_SUBSYS)
#define	fs_initcall(fn)		__define_initcall(fn, LINUX_INITCALL_FS)
#define	device_initcall(fn)	__define_initcall(fn, LINUX_INITCALL_DEVICE)
#define	late_initcall(fn)	__define_initcall(fn, LINUX_INITCALL_LATE)
#define	late_initcall_sync(fn)	late_initcall(fn)

#define	module_init(fn)		device_initcall(fn)
#define	module_exit(fn)							      \
	__LINUX_INITCALL_ENTRY(fn, NULL, fn, LINUX_INITCALL_DEVICE)

#define	linux_initcalls_run	linux_linux_initcalls_run
#define	linux_exitcalls_run	linux_linux_exitcalls_run

int	linux_initcalls_run(const char *, const void *const *,
	    const void *const *);
void	linux_exitcalls_run(const char *, const void *const *,
	    const void *const *);

/*
 * The link set is declared only where it is run; see
 * __LINUX_LINK_SET_ANCHOR in <linux/static_init_netbsd.h>.
 */
#define	LINUX_INITCALLS_RUN()						      \
	({								      \
		__LINUX_LINK_SET_ANCHOR(linux_initcalls);		      \
		__link_set_decl(linux_initcalls,			      \
		    const struct linux_initcall);			      \
		linux_initcalls_run(NULL,				      \
		    (const void *const *)__link_set_start(linux_initcalls),   \
		    (const void *const *)__link_set_end(linux_initcalls));    \
	})
#define	LINUX_EXITCALLS_RUN()						      \
	({								      \
		__LINUX_LINK_SET_ANCHOR(linux_initcalls);		      \
		__link_set_decl(linux_initcalls,			      \
		    const struct linux_initcall);			      \
		linux_exitcalls_run(NULL,				      \
		    (const void *const *)__link_set_start(linux_initcalls),   \
		    (const void *const *)__link_set_end(linux_initcalls));    \
	})

#endif  /* _LINUX_INIT_H_ */
