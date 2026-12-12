/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2010-2011 Monthadar Al Jaberi, TerraNet AB
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer,
 *    without modification.
 * 2. Redistributions in binary form must reproduce at minimum a disclaimer
 *    similar to the "NO WARRANTY" disclaimer below ("Disclaimer") and any
 *    redistribution must be conditioned upon including a substantially
 *    similar Disclaimer requirement for further binary redistribution.
 *
 * NO WARRANTY
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF NONINFRINGEMENT, MERCHANTIBILITY
 * AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL
 * THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE FOR SPECIAL, EXEMPLARY,
 * OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER
 * IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
 * THE POSSIBILITY OF SUCH DAMAGES.
 */

/*
 * wtap(4) on NetBSD: the pseudo-device attachment and the control
 * interface, in place of FreeBSD's if_wtap_module.c and its character
 * devices (/dev/wtapctl, /dev/visctl).  Everything goes through sysctl:
 *
 *	net.wtap.create=N	create radio wtapN (0 <= N < 64)
 *	net.wtap.destroy=N	destroy it
 *	net.wtap.medium=1	open the medium (0 closes it; closed at boot)
 *	net.wtap.link="A B"	wtapB hears what wtapA sends
 *	net.wtap.unlink="A B"	it no longer does
 *
 * Radios are 802.11 devices for ifconfig wlanN create wlandev wtapN.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include <net/if.h>
#include <net/if_media.h>

#include "if_wtapvar.h"
#include "if_medium.h"
#include "wtap_hal/hal.h"
#include "plugins/visibility.h"

#include "ioconf.h"

MALLOC_DEFINE(M_WTAP, "wtap", "wtap wireless simulator");
MALLOC_DEFINE(M_WTAP_PACKET, "wtap packet", "wtap wireless simulator packet");
MALLOC_DEFINE(M_WTAP_RXBUF, "wtap rxbuf",
    "wtap wireless simulator receive buffer");
MALLOC_DEFINE(M_WTAP_PLUGIN, "wtap plugin", "wtap wireless simulator plugin");

static struct wtap_hal *wtap_hal;
static struct visibility_plugin *wtap_plugin;
static kmutex_t wtap_ctl_lock;		/* serialises the controls */
static struct sysctllog *wtap_sysctllog;

/*
 * The controls, for the sysctl handlers and for tests that run in the
 * kernel (tests/net/net80211).
 */
int
wtap_create(int id)
{
	int error;

	if (id < 0 || id >= MAX_NBR_WTAP)
		return EINVAL;
	mutex_enter(&wtap_ctl_lock);
	error = new_wtap(wtap_hal, id) ? EEXIST : 0;
	mutex_exit(&wtap_ctl_lock);
	return error;
}

int
wtap_destroy(int id)
{
	int error;

	if (id < 0 || id >= MAX_NBR_WTAP)
		return EINVAL;
	mutex_enter(&wtap_ctl_lock);
	error = free_wtap(wtap_hal, id) ? ENOENT : 0;
	mutex_exit(&wtap_ctl_lock);
	return error;
}

void
wtap_medium(bool open)
{

	if (open)
		medium_open(wtap_hal->hal_md);
	else
		medium_close(wtap_hal->hal_md);
}

int
wtap_link(int id1, int id2, bool link)
{

	if (id1 < 0 || id1 >= MAX_NBR_WTAP || id2 < 0 || id2 >= MAX_NBR_WTAP)
		return EINVAL;
	visibility_link(&wtap_plugin->base, id1, id2, link ? 1 : 0);
	return 0;
}

static int
wtap_sysctl_id(SYSCTLFN_ARGS, int *idp)
{
	struct sysctlnode node = *rnode;
	int id = -1, error;

	node.sysctl_data = &id;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	*idp = id;
	return 0;
}

static int
wtap_sysctl_create(SYSCTLFN_ARGS)
{
	int id = -1, error;

	error = wtap_sysctl_id(SYSCTLFN_CALL(rnode), &id);
	if (error || newp == NULL)
		return error;
	return wtap_create(id);
}

static int
wtap_sysctl_destroy(SYSCTLFN_ARGS)
{
	int id = -1, error;

	error = wtap_sysctl_id(SYSCTLFN_CALL(rnode), &id);
	if (error || newp == NULL)
		return error;
	return wtap_destroy(id);
}

static int
wtap_sysctl_medium(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int open = wtap_hal->hal_md->open, error;

	node.sysctl_data = &open;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	wtap_medium(open != 0);
	return 0;
}

/* "A B" (or "A,B"): two radio ids. */
static int
wtap_sysctl_linkop(SYSCTLFN_ARGS, bool link)
{
	struct sysctlnode node = *rnode;
	char buf[32] = "";
	const char *p;
	char *ep;
	long long id1, id2;
	int error;

	node.sysctl_data = buf;
	node.sysctl_size = sizeof(buf);
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	buf[sizeof(buf) - 1] = '\0';
	p = buf;
	id1 = strtoll(p, &ep, 10);
	if (ep == p || (*ep != ' ' && *ep != ','))
		return EINVAL;
	p = ep + 1;
	id2 = strtoll(p, &ep, 10);
	if (ep == p || *ep != '\0')
		return EINVAL;
	if (id1 < 0 || id1 >= MAX_NBR_WTAP || id2 < 0 || id2 >= MAX_NBR_WTAP)
		return EINVAL;
	return wtap_link(id1, id2, link);
}

static int
wtap_sysctl_link(SYSCTLFN_ARGS)
{

	return wtap_sysctl_linkop(SYSCTLFN_CALL(rnode), true);
}

static int
wtap_sysctl_unlink(SYSCTLFN_ARGS)
{

	return wtap_sysctl_linkop(SYSCTLFN_CALL(rnode), false);
}

static void
wtap_sysctl_init(void)
{
	const struct sysctlnode *rnode;

	if (sysctl_createv(&wtap_sysctllog, 0, NULL, &rnode, 0, CTLTYPE_NODE,
	    "wtap", SYSCTL_DESCR("wtap(4) software 802.11 radios"),
	    NULL, 0, NULL, 0, CTL_NET, CTL_CREATE, CTL_EOL) != 0)
		return;
	sysctl_createv(&wtap_sysctllog, 0, &rnode, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_INT, "create", SYSCTL_DESCR("Create radio wtapN"),
	    wtap_sysctl_create, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&wtap_sysctllog, 0, &rnode, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_INT, "destroy", SYSCTL_DESCR("Destroy radio wtapN"),
	    wtap_sysctl_destroy, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&wtap_sysctllog, 0, &rnode, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_INT, "medium", SYSCTL_DESCR("Medium open (1) or closed"),
	    wtap_sysctl_medium, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&wtap_sysctllog, 0, &rnode, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_STRING, "link", SYSCTL_DESCR("\"A B\": wtapB hears wtapA"),
	    wtap_sysctl_link, 0, NULL, 32, CTL_CREATE, CTL_EOL);
	sysctl_createv(&wtap_sysctllog, 0, &rnode, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_STRING, "unlink",
	    SYSCTL_DESCR("\"A B\": wtapB no longer hears wtapA"),
	    wtap_sysctl_unlink, 0, NULL, 32, CTL_CREATE, CTL_EOL);
}

void
wtapattach(int count)
{

	/* The radios are 802.11 devices; the stack is up first. */
	ieee80211_init0();

	mutex_init(&wtap_ctl_lock, MUTEX_DEFAULT, IPL_NONE);
	wtap_hal = malloc(sizeof(*wtap_hal), M_WTAP, M_WAITOK | M_ZERO);
	init_hal(wtap_hal);
	wtap_plugin = malloc(sizeof(*wtap_plugin), M_WTAP_PLUGIN,
	    M_WAITOK | M_ZERO);
	wtap_plugin->base.wp_hal = wtap_hal;
	wtap_plugin->base.init = visibility_init;
	wtap_plugin->base.deinit = visibility_deinit;
	wtap_plugin->base.work = visibility_work;
	register_plugin(wtap_hal, &wtap_plugin->base);
	wtap_sysctl_init();
}
