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
 * Kernel side of t_linux_acpi: how ACPI notifies reach Linux drivers
 * through the DRM compat layer (drmkms_linux): the layer listens to the
 * kernel's ACPI notifies (acpi_notify_post, as acpivga(4) and
 * acpiacad(4) post them) only while a Linux notifier is registered,
 * and hands them to the chain with Linux's class and bus id.  Needs
 * ACPI.  kern.linux_acpi_test.run = N runs case N; .result says "ok"
 * or what went wrong.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <linux/device_netbsd.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/module.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <dev/acpi/acpireg.h>
#include <dev/acpi/acpivar.h>

#include <linux/acpi.h>
#include <linux/notifier.h>

#include <acpi/acpi_bus.h>

static char result[256];

#define	FAIL(...)	do {						      \
	snprintf(result, sizeof(result), "line %d: ", __LINE__);	      \
	snprintf(result + strlen(result), sizeof(result) - strlen(result),    \
	    __VA_ARGS__);						      \
	goto out;							      \
} while (0)
#define	CHECK(cond)	do {						      \
	if (!(cond))							      \
		FAIL("%s", #cond);					      \
} while (0)

static struct {
	unsigned	calls;
	char		class[20];
	char		bus_id[8];
	uint32_t	type;
	int		ret;		/* what the notifier returns */
} seen;

static int
test_notifier(struct notifier_block *nb, unsigned long val, void *data)
{
	const struct acpi_bus_event *event = data;

	seen.calls++;
	strlcpy(seen.class, event->device_class, sizeof(seen.class));
	strlcpy(seen.bus_id, event->bus_id, sizeof(seen.bus_id));
	seen.type = event->type;
	return seen.ret;
}

static struct notifier_block test_nb = {
	.notifier_call = test_notifier,
};

/* A device handle to notify on: \_SB_.  */
static ACPI_HANDLE
sb_handle(void)
{
	ACPI_HANDLE h;

	if (ACPI_FAILURE(AcpiGetHandle(NULL, __UNCONST("\\_SB_"), &h)))
		return NULL;
	return h;
}

/*
 * 1. Nothing registered: the layer does not listen, and a notify goes
 *    by it (no listener consumes it).
 */
static void
test_idle(void)
{
	ACPI_HANDLE h;

	if ((h = sb_handle()) == NULL)
		FAIL("skip: no ACPI namespace");
	CHECK(!linux_acpi_listening());
	memset(&seen, 0, sizeof(seen));
	CHECK(!acpi_notify_post(ACPI_NOTIFY_CLASS_VIDEO, h, 0x80));
	CHECK(!acpi_notify_post(ACPI_NOTIFY_CLASS_AC, h, 0x80));
	CHECK(seen.calls == 0);
	strlcpy(result, "ok", sizeof(result));
out:	;
}

/*
 * 2. A registered notifier hears the notifies with Linux's class, bus
 *    id and type, and consumes them by returning NOTIFY_BAD; the layer
 *    listens only while it is registered, and an unregistered block is
 *    -ENOENT.
 */
static void
test_chain(void)
{
	ACPI_HANDLE h;
	bool registered = false;

	if ((h = sb_handle()) == NULL)
		FAIL("skip: no ACPI namespace");
	memset(&seen, 0, sizeof(seen));
	seen.ret = NOTIFY_OK;
	CHECK(register_acpi_notifier(&test_nb) == 0);
	registered = true;
	CHECK(linux_acpi_listening());
	CHECK(!acpi_notify_post(ACPI_NOTIFY_CLASS_VIDEO, h, 0x81));
	CHECK(seen.calls == 1);
	CHECK(strcmp(seen.class, ACPI_NOTIFY_CLASS_VIDEO) == 0);
	CHECK(strcmp(seen.bus_id, "_SB_") == 0);
	CHECK(seen.type == 0x81);
	seen.ret = NOTIFY_BAD;
	CHECK(acpi_notify_post(ACPI_NOTIFY_CLASS_AC, h, 0x80));
	CHECK(seen.calls == 2);
	CHECK(strcmp(seen.class, ACPI_NOTIFY_CLASS_AC) == 0);
	CHECK(unregister_acpi_notifier(&test_nb) == 0);
	registered = false;
	CHECK(!linux_acpi_listening());
	CHECK(!acpi_notify_post(ACPI_NOTIFY_CLASS_VIDEO, h, 0x80));
	CHECK(seen.calls == 2);
	CHECK(unregister_acpi_notifier(&test_nb) == -ENOENT);
	strlcpy(result, "ok", sizeof(result));
out:	if (registered)
		(void)unregister_acpi_notifier(&test_nb);
}

/*
 * 3. Many notifies of every class the kernel posts, as a laptop's
 *    firmware sends them (display switching, brightness, power
 *    source), with and without a notifier; then the layer is idle again.
 */
static void
test_storm(void)
{
	static const uint32_t notifies[] = {
		0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89,
		0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f,
	};
	ACPI_HANDLE h;
	unsigned i, round;

	if ((h = sb_handle()) == NULL)
		FAIL("skip: no ACPI namespace");
	memset(&seen, 0, sizeof(seen));
	seen.ret = NOTIFY_DONE;
	for (round = 0; round < 2; round++) {
		if (round == 1)
			CHECK(register_acpi_notifier(&test_nb) == 0);
		for (i = 0; i < 100 * __arraycount(notifies); i++) {
			(void)acpi_notify_post(ACPI_NOTIFY_CLASS_VIDEO, h,
			    notifies[i % __arraycount(notifies)]);
			(void)acpi_notify_post(ACPI_NOTIFY_CLASS_AC, h,
			    notifies[i % __arraycount(notifies)]);
		}
		if (round == 1)
			CHECK(unregister_acpi_notifier(&test_nb) == 0);
	}
	CHECK(seen.calls == 2 * 100 * __arraycount(notifies));
	CHECK(!linux_acpi_listening());
	strlcpy(result, "ok", sizeof(result));
out:	;
}

static int
sysctl_run(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int n = 0, error;

	node.sysctl_data = &n;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	strlcpy(result, "no such case", sizeof(result));
	switch (n) {
	case 1:	test_idle(); break;
	case 2:	test_chain(); break;
	case 3:	test_storm(); break;
	}
	return 0;
}

static struct sysctllog *clog;

MODULE(MODULE_CLASS_MISC, linux_acpi_tester, "drmkms_linux");

static int
linux_acpi_tester_modcmd(modcmd_t cmd, void *arg __unused)
{
	const struct sysctlnode *rnode = NULL;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    0, CTLTYPE_NODE, "linux_acpi_test",
		    SYSCTL_DESCR("Linux ACPI notifier tests"),
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_READWRITE, CTLTYPE_INT, "run",
			    SYSCTL_DESCR("Run test N"),
			    sysctl_run, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    0, CTLTYPE_STRING, "result",
			    SYSCTL_DESCR("Outcome"),
			    NULL, 0, result, sizeof(result), CTL_CREATE,
			    CTL_EOL);
		if (error)
			sysctl_teardown(&clog);
		return error;
	case MODULE_CMD_FINI:
		sysctl_teardown(&clog);
		return 0;
	default:
		return ENOTTY;
	}
}
