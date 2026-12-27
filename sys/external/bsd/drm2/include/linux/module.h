/*	$NetBSD: module.h,v 1.13 2022/10/25 23:31:49 riastradh Exp $	*/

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

#ifndef _LINUX_MODULE_H_
#define _LINUX_MODULE_H_

/* XXX Get this first so we don't nuke the module_init declaration.  */

#include <sys/cdefs.h>

#include <linux/export.h>
#include <linux/init.h>
#include <linux/moduleparam.h>
#include <linux/rbtree.h>
#include <linux/stringify.h>
#include <linux/mutex.h>
#include <linux/elf.h>		/* as Linux: modules are ELF objects */
#include <linux/kmod.h>

#include <linux/error-injection.h>

#define	MODULE_AUTHOR(AUTHOR)
#define	MODULE_DESCRIPTION(DESCRIPTION)
#define	MODULE_DEVICE_TABLE(DESCRIPTION, IDLIST)
#define	MODULE_LICENSE(LICENSE)
#define	MODULE_VERSION(VERSION)
/*
 * The firmware a module may load, as in Linux's .modinfo: one string
 * per name in section linux_firmware, which the build reads back out of
 * the objects (objcopy -O binary -j linux_firmware) to know what to
 * install.  Being compiled, it sees what the preprocessor chose.
 */
#define	MODULE_FIRMWARE(FIRMWARE)					      \
	LINUX_MODULE_FIRMWARE_(FIRMWARE, __COUNTER__)
#define	LINUX_MODULE_FIRMWARE_(FIRMWARE, N)				      \
	LINUX_MODULE_FIRMWARE__(FIRMWARE, N)
#define	LINUX_MODULE_FIRMWARE__(FIRMWARE, N)				      \
	static const char linux_module_firmware_##N[]			      \
	    __used __section("linux_firmware") __aligned(1) = FIRMWARE

/* Module references are NetBSD's (module(9)); Linux code's are no-ops. */
#define	try_module_get(m)	((void)(m), true)
#define	module_put(m)		((void)(m))
#define	__module_get(m)		((void)(m))

/*
 * A symbol of another module, if that module is loaded.  The modules
 * Linux code asks for this way (other subsystems' drivers) do not
 * exist here, so the answer is always that it is not.
 */
#define	symbol_get(x)		((void)sizeof(&(x)), (typeof(&(x)))NULL)
#define	symbol_put(x)		((void)sizeof(&(x)))

#define	MODULE_ALIAS(ALIAS)
#define	MODULE_IMPORT_NS(NS)		/* symbol namespaces: none */
#define	MODULE_INFO(TAG, INFO)
#define	MODULE_SOFTDEP(DEP)

/*
 * Linux's MODULE means "built as a loadable module"; NetBSD's <sys/module.h>
 * defines MODULE() as the module declaration macro.  So that upstream
 * code sees Linux's meaning (undefined: as if built in), compat headers
 * do not include <sys/module.h>; NetBSD glue includes it itself.
 */

/*
 * Which module code belongs to: an address that is the same in all of
 * a module's files and differs between modules.  Linux code compares
 * it (is this dma-buf mine?), so it cannot be null, or everything would
 * belong to everyone.  There is nothing in it but the name.  Weak, as
 * every file has a copy and the linker keeps one.
 */
struct module;
#ifdef	KBUILD_MODNAME_ID
#define	LINUX_THIS_MODULE_NAME_(id)	linux_this_module_##id
#define	LINUX_THIS_MODULE_NAME(id)	LINUX_THIS_MODULE_NAME_(id)
#define	LINUX_THIS_MODULE	LINUX_THIS_MODULE_NAME(KBUILD_MODNAME_ID)
extern char LINUX_THIS_MODULE[];
char LINUX_THIS_MODULE[] __weak __aligned(8) = KBUILD_MODNAME;
#define	THIS_MODULE	((struct module *)(void *)LINUX_THIS_MODULE)
#else
#define	THIS_MODULE	((struct module *)NULL)
#endif

/*
 * A driver whose module_init registers it and whose module_exit
 * unregisters it, with any extra arguments.
 */
#define	module_driver(__driver, __register, __unregister, ...)		      \
	static int __init						      \
	__driver##_init(void)						      \
	{								      \
		return __register(&(__driver), ##__VA_ARGS__);		      \
	}								      \
	module_init(__driver##_init);					      \
	static void __exit						      \
	__driver##_exit(void)						      \
	{								      \
		__unregister(&(__driver), ##__VA_ARGS__);		      \
	}								      \
	module_exit(__driver##_exit)

#define	__MODULE_STRING(x)	__STRING(x)

#endif  /* _LINUX_MODULE_H_ */
