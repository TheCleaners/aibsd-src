/*	$NetBSD$	*/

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
 * Listeners for the notifies of ACPI devices owned by other drivers.
 *
 * Some firmware talks to a driver other than the one that owns the
 * ACPI device: on AMD graphics, the firmware raises a notify on the
 * display adapter (acpivga) to ask the GPU driver, through the ATIF
 * method, to change the panel brightness; GPU drivers also follow the
 * AC adapter (acpiacad) to adapt their power use.  The owning driver
 * posts each notify here, with a class naming the kind of device, and
 * every listener sees it.  A listener that consumes the event says so,
 * and the owner then treats it as handled.
 *
 * Notifies are delivered in thread context (ACPICA's notify queue), and
 * listeners may evaluate ACPI methods and sleep.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/kmem.h>
#include <sys/once.h>
#include <sys/queue.h>
#include <sys/rwlock.h>

#include <dev/acpi/acpireg.h>
#include <dev/acpi/acpivar.h>

struct acpi_notify_listener {
	LIST_ENTRY(acpi_notify_listener)	anl_entry;
	acpi_notify_listener_t			anl_func;
	void					*anl_arg;
};

static struct {
	krwlock_t				lock;
	LIST_HEAD(, acpi_notify_listener)	list;
} acpi_notify_listeners __cacheline_aligned;

static int
acpi_notify_listeners_init(void)
{

	rw_init(&acpi_notify_listeners.lock);
	LIST_INIT(&acpi_notify_listeners.list);
	return 0;
}

static void
acpi_notify_listeners_ensure(void)
{
	static ONCE_DECL(once);

	RUN_ONCE(&once, acpi_notify_listeners_init);
}

/*
 * acpi_notify_listen:
 *
 *	Call func(arg, class, handle, notify) for every notify posted
 *	from now on.  Returns the handle for acpi_notify_unlisten.
 */
struct acpi_notify_listener *
acpi_notify_listen(acpi_notify_listener_t func, void *arg)
{
	struct acpi_notify_listener *anl;

	acpi_notify_listeners_ensure();
	anl = kmem_alloc(sizeof(*anl), KM_SLEEP);
	anl->anl_func = func;
	anl->anl_arg = arg;
	rw_enter(&acpi_notify_listeners.lock, RW_WRITER);
	LIST_INSERT_HEAD(&acpi_notify_listeners.list, anl, anl_entry);
	rw_exit(&acpi_notify_listeners.lock);
	return anl;
}

/*
 * acpi_notify_unlisten:
 *
 *	Stop a listener.  Waits until no call to it is in progress.
 */
void
acpi_notify_unlisten(struct acpi_notify_listener *anl)
{

	rw_enter(&acpi_notify_listeners.lock, RW_WRITER);
	LIST_REMOVE(anl, anl_entry);
	rw_exit(&acpi_notify_listeners.lock);
	kmem_free(anl, sizeof(*anl));
}

/*
 * acpi_notify_post:
 *
 *	Pass a notify on the device handle, of the given class
 *	(ACPI_NOTIFY_CLASS_*), to the listeners.  True if one of them
 *	consumed it.
 */
bool
acpi_notify_post(const char *class, ACPI_HANDLE handle, uint32_t notify)
{
	struct acpi_notify_listener *anl;
	bool consumed = false;

	acpi_notify_listeners_ensure();
	rw_enter(&acpi_notify_listeners.lock, RW_READER);
	LIST_FOREACH(anl, &acpi_notify_listeners.list, anl_entry) {
		if ((*anl->anl_func)(anl->anl_arg, class, handle, notify))
			consumed = true;
	}
	rw_exit(&acpi_notify_listeners.lock);
	return consumed;
}
