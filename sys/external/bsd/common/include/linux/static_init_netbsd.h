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

#ifndef	_LINUX_STATIC_INIT_NETBSD_H_
#define	_LINUX_STATIC_INIT_NETBSD_H_

/*
 * Static initialization of Linux kernel objects.
 *
 * Linux defines statically initialized locks and containers at file
 * scope -- `static DEFINE_MUTEX(lock);' -- with no init call.  NetBSD's
 * kmutex_t and friends must be initialized at run time.  So each such
 * DEFINE_* macro also registers an init/fini pair in the link set
 * linux_static_init, and every module that contains Linux code runs its
 * set when it loads, before any Linux code, and the fini functions when
 * it unloads:
 *
 *	LINUX_STATIC_INIT_RUN();	in the module's init
 *	LINUX_STATIC_FINI_RUN();	in the module's fini
 *
 * In a kernel with everything built in, all modules' entries land in
 * one set and each module would run all of them, so entries record
 * whether they have been initialized and only act once.
 */

#include <sys/cdefs.h>
#include <sys/stdbool.h>

struct linux_static_init {
	void	(*lsi_init)(void *);
	void	(*lsi_fini)(void *);
	void	*lsi_obj;
	bool	*lsi_done;
	const char *lsi_name;
};

/*
 * __LINUX_STATIC_INIT(name, initfn, finifn): register &name; the
 * object's own definition must come just before, so that a `static'
 * written by the caller applies to it.  initfn/finifn take a pointer
 * to the object's type.
 */
#define	__LINUX_STATIC_INIT(name, initfn, finifn)			      \
	; static bool __lsi_done_##name;				      \
	static void __lsi_init_##name(void *__p) { initfn(__p); }	      \
	static void __lsi_fini_##name(void *__p) { finifn(__p); }	      \
	static const struct linux_static_init __lsi_##name = {		      \
		.lsi_init = __lsi_init_##name,				      \
		.lsi_fini = __lsi_fini_##name,				      \
		.lsi_obj = &(name),					      \
		.lsi_done = &__lsi_done_##name,				      \
		.lsi_name = #name,					      \
	};								      \
	__link_set_add_rodata(linux_static_init, __lsi_##name)

#define	linux_static_init_run	linux_linux_static_init_run
#define	linux_static_fini_run	linux_linux_static_fini_run

void	linux_static_init_run(const void *const *, const void *const *);
void	linux_static_fini_run(const void *const *, const void *const *);

/*
 * The link set is declared only where it is run: __link_set_decl emits a
 * weak reference to its end, which the kernel's module linker rejects
 * when unresolved.  So that a module with no entries (TTM has no
 * module_init) still has the set, running it adds an anchor entry,
 * pointing to linux_link_set_anchor, which the run loops skip.  (Not a
 * null pointer: a module's linker script lists only the sets whose
 * entries have relocations; see sys/conf/mkldscript.sh.)
 */
extern const char linux_link_set_anchor[];
#define	__LINUX_LINK_SET_ANCHOR(set)					      \
	static const void *const __linux_link_set_anchor_##set		      \
	    __section("link_set_" #set) __used = linux_link_set_anchor
#define	LINUX_STATIC_INIT_RUN()						      \
	({								      \
		__LINUX_LINK_SET_ANCHOR(linux_static_init);		      \
		__link_set_decl(linux_static_init,			      \
		    const struct linux_static_init);			      \
		linux_static_init_run(					      \
		    (const void *const *)__link_set_start(linux_static_init), \
		    (const void *const *)__link_set_end(linux_static_init));  \
	})
#define	LINUX_STATIC_FINI_RUN()						      \
	({								      \
		__LINUX_LINK_SET_ANCHOR(linux_static_init);		      \
		__link_set_decl(linux_static_init,			      \
		    const struct linux_static_init);			      \
		linux_static_fini_run(					      \
		    (const void *const *)__link_set_start(linux_static_init), \
		    (const void *const *)__link_set_end(linux_static_init));  \
	})

#endif	/* _LINUX_STATIC_INIT_NETBSD_H_ */
