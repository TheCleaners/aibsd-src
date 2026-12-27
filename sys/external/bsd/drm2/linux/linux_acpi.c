/*	$NetBSD: linux_acpi.c,v 1.2 2022/02/28 17:15:30 riastradh Exp $	*/

/*-
 * Copyright (c) 2022 The NetBSD Foundation, Inc.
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_acpi.c,v 1.2 2022/02/28 17:15:30 riastradh Exp $");

#include <sys/param.h>
#include <sys/mutex.h>
#include <sys/once.h>
#include <sys/pslist.h>

#include <dev/acpi/acpireg.h>
#include <dev/acpi/acpivar.h>

#include <linux/acpi.h>
#include <linux/notifier.h>
#include <linux/pci.h>
#include <linux/string.h>

#include <acpi/acpi_bus.h>

#define	_COMPONENT	ACPI_BUS_COMPONENT
ACPI_MODULE_NAME("linux_acpi")

/*
 * Point the pointers of an ACPI object, which ACPICA built in one
 * buffer at old, into the copy of that buffer at new.  Pointers out of
 * the buffer (references to namespace nodes) stay.
 */
static void
linux_acpi_relocate(ACPI_OBJECT *obj, const char *old, char *new, size_t len)
{
	void **pp;
	UINT32 i;

	switch (obj->Type) {
	case ACPI_TYPE_STRING:
		pp = (void **)&obj->String.Pointer;
		break;
	case ACPI_TYPE_BUFFER:
		pp = (void **)&obj->Buffer.Pointer;
		break;
	case ACPI_TYPE_PACKAGE:
		pp = (void **)&obj->Package.Elements;
		break;
	default:
		return;
	}
	if (*pp != NULL && (const char *)*pp >= old &&
	    (const char *)*pp < old + len)
		*pp = new + ((const char *)*pp - old);
	if (obj->Type == ACPI_TYPE_PACKAGE && obj->Package.Elements != NULL)
		for (i = 0; i < obj->Package.Count; i++)
			linux_acpi_relocate(&obj->Package.Elements[i], old, new,
			    len);
}

/*
 * Move a result that ACPICA allocated into a kmalloc buffer, which
 * Linux code frees with kfree.
 */
static void *
linux_acpi_to_kmalloc(ACPI_BUFFER *buf)
{
	char *copy;

	copy = kmalloc(buf->Length, GFP_KERNEL);
	if (copy != NULL) {
		memcpy(copy, buf->Pointer, buf->Length);
		linux_acpi_relocate((ACPI_OBJECT *)copy, buf->Pointer, copy,
		    buf->Length);
	}
	AcpiOsFree(buf->Pointer);
	buf->Pointer = copy;
	return copy;
}

acpi_status
acpi_evaluate_object(acpi_handle handle, const char *pathname,
    struct acpi_object_list *args, struct acpi_buffer *ret)
{
	ACPI_BUFFER *buf = (ACPI_BUFFER *)ret;
	ACPI_STATUS rv;
	bool alloc;

	alloc = buf != NULL && buf->Length == ACPI_ALLOCATE_BUFFER;
	rv = AcpiEvaluateObject(handle, __UNCONST(pathname),
	    (ACPI_OBJECT_LIST *)args, buf);
	if (ACPI_SUCCESS(rv) && alloc && buf->Pointer != NULL &&
	    linux_acpi_to_kmalloc(buf) == NULL)
		rv = AE_NO_MEMORY;
	return rv;
}

union acpi_object *
acpi_evaluate_dsm(acpi_handle handle, const guid_t *uuid, u64 rev, u64 func,
    union acpi_object *argv4)
{
	ACPI_OBJECT_LIST arg;
	ACPI_OBJECT params[4];
	ACPI_BUFFER buf;
	ACPI_STATUS rv;

	if (handle == NULL)
		handle = ACPI_ROOT_OBJECT;

	arg.Count = 4;
	arg.Pointer = params;
	params[0].Type = ACPI_TYPE_BUFFER;
	params[0].Buffer.Length = 16;
	params[0].Buffer.Pointer = (char *)__UNCONST(uuid);
	params[1].Type = ACPI_TYPE_INTEGER;
	params[1].Integer.Value = rev;
	params[2].Type = ACPI_TYPE_INTEGER;
	params[2].Integer.Value = func;
	if (argv4 != NULL) {
		params[3] = *(ACPI_OBJECT *)argv4;
	} else {
		params[3].Type = ACPI_TYPE_PACKAGE;
		params[3].Package.Count = 0;
		params[3].Package.Elements = NULL;
	}

	buf.Pointer = NULL;
	buf.Length = ACPI_ALLOCATE_BUFFER;

	rv = AcpiEvaluateObject(handle, __UNCONST("_DSM"), &arg, &buf);
	if (ACPI_SUCCESS(rv) && buf.Pointer != NULL)
		return linux_acpi_to_kmalloc(&buf);
	return NULL;
}

union acpi_object *
acpi_evaluate_dsm_typed(acpi_handle handle, const guid_t *uuid, u64 rev,
    u64 func, union acpi_object *argv4, acpi_object_type type)
{
	union acpi_object *obj;

	obj = acpi_evaluate_dsm(handle, uuid, rev, func, argv4);
	if (obj != NULL && obj->type != type) {
		ACPI_FREE(obj);
		obj = NULL;
	}
	return obj;
}

bool
acpi_check_dsm(acpi_handle handle, const guid_t *uuid, u64 rev, u64 funcs)
{
	ACPI_OBJECT *obj;
	uint64_t mask = 0;
	int i;

	if (funcs == 0)
		return false;

	obj = (ACPI_OBJECT *)acpi_evaluate_dsm(handle, uuid, rev, 0, NULL);
	if (obj == NULL)
		return false;

	if (obj->Type == ACPI_TYPE_INTEGER)
		mask = obj->Integer.Value;
	else if (obj->Type == ACPI_TYPE_BUFFER)
		for (i = 0; i < obj->Buffer.Length && i < 8; i++)
			mask |= (uint64_t)obj->Buffer.Pointer[i] << (i * 8);
	ACPI_FREE(obj);

	if ((mask & 0x1) == 0x1 && (mask & funcs) == funcs)
		return true;
	return false;
}

/*
 * A Linux struct acpi_device is a NetBSD ACPI device node: the node
 * acpi(4) made for the device in the namespace.  Only PCI devices have
 * one here, found when the pci_dev is made (linux_pci.c).
 */
struct acpi_device *
linux_acpi_companion(struct device *dev)
{

	if (!dev_is_pci(dev))
		return NULL;
	return (struct acpi_device *)to_pci_dev(dev)->pd_ad;
}

acpi_handle
linux_acpi_handle(struct device *dev)
{

	return acpi_device_handle(ACPI_COMPANION(dev));
}

/*
 * The first ACPI device whose _HID (or a _CID) is hid and, if uid is
 * not NULL, whose _UID is uid.  NetBSD keeps no hardware revision
 * (_HRV) in its nodes, so a query for one (hrv != -1) matches nothing.
 */
struct acpi_device *
acpi_dev_get_first_match_dev(const char *hid, const char *uid, int64_t hrv)
{
	const char *const ids[] = { hid, NULL };
	struct acpi_devnode *ad;
	ACPI_DEVICE_INFO *di;

	if (acpi_softc == NULL || hrv != -1)
		return NULL;
	SIMPLEQ_FOREACH(ad, &acpi_softc->sc_head, ad_list) {
		di = ad->ad_devinfo;
		if (di == NULL || di->Type != ACPI_TYPE_DEVICE)
			continue;
		if (!acpi_match_hid(di, ids))
			continue;
		if (uid != NULL &&
		    ((di->Valid & ACPI_VALID_UID) == 0 ||
			strcmp(di->UniqueId.String, uid) != 0))
			continue;
		return (struct acpi_device *)ad;
	}
	return NULL;
}

/*
 * The child of parent whose _ADR is address, or NULL.  As Linux's, a
 * child that is present (_STA) is preferred over one that is not when
 * several share the address; check_children is Linux's further
 * tie-break among those, by whether they have children.
 */
struct acpi_device *
acpi_find_child_device(struct acpi_device *parent, uint64_t address,
    bool check_children)
{
	struct acpi_devnode *const pad = (struct acpi_devnode *)parent;
	struct acpi_devnode *ad, *found = NULL;
	ACPI_DEVICE_INFO *di;
	int score, best = -1;

	if (pad == NULL)
		return NULL;
	SIMPLEQ_FOREACH(ad, &pad->ad_child_head, ad_child_list) {
		di = ad->ad_devinfo;
		if (di == NULL || (di->Valid & ACPI_VALID_ADR) == 0 ||
		    di->Address != address)
			continue;
		score = 0;
		if (acpi_device_present(ad->ad_handle))
			score += 2;
		if (check_children && !SIMPLEQ_EMPTY(&ad->ad_child_head))
			score += 1;
		if (score > best) {
			best = score;
			found = ad;
		}
	}
	return (struct acpi_device *)found;
}

/*
 * acpi_dev_get_resources(adev, list, preproc, data)
 *
 *	Call preproc on each resource of adev's _CRS.  As Linux's, a
 *	negative value from it stops the walk and is returned, and a
 *	positive one means it has dealt with the resource.  Linux turns
 *	the others (zero) into entries on list; that is not done here,
 *	and such a resource ends the walk with -EOPNOTSUPP.
 */
struct linux_acpi_getres {
	int	(*preproc)(struct acpi_resource *, void *);
	void	*data;
	int	error;
};

static ACPI_STATUS
linux_acpi_getres_cb(ACPI_RESOURCE *res, void *cookie)
{
	struct linux_acpi_getres *gr = cookie;
	int ret;

	ret = (*gr->preproc)(res, gr->data);
	if (ret > 0)
		return AE_OK;
	gr->error = ret < 0 ? ret : -EOPNOTSUPP;
	return AE_CTRL_TERMINATE;
}

int
acpi_dev_get_resources(struct acpi_device *adev, struct list_head *list,
    int (*preproc)(struct acpi_resource *, void *), void *data)
{
	struct linux_acpi_getres gr = { .preproc = preproc, .data = data };
	ACPI_STATUS rv;

	if (adev == NULL || preproc == NULL)
		return -EINVAL;
	rv = AcpiWalkResources(((struct acpi_devnode *)adev)->ad_handle,
	    "_CRS", linux_acpi_getres_cb, &gr);
	if (gr.error)
		return gr.error;
	if (ACPI_FAILURE(rv) && rv != AE_NOT_FOUND)
		return -EIO;
	return 0;
}

/*
 * The chain of register_acpi_notifier: Linux's ACPI drivers (video,
 * AC adapter, ...) pass their events to it.  Its callers evaluate ACPI
 * methods, which may sleep, so calls run under a mutex rather than in
 * a pserialize read section.
 *
 * The chain hears the kernel's ACPI notifies only while it has a
 * member: the listener (acpi_notify_listen) is installed with the
 * first notifier and removed with the last, so loading the layer, or a
 * driver that never registers one (or fails before it does), leaves
 * the kernel's ACPI notify path as it was.  listen_lock orders
 * installing and removing; the listener itself takes only lock.
 */
static struct {
	kmutex_t		listen_lock;	/* listener; before lock */
	kmutex_t		lock;		/* list */
	struct pslist_head	list;
	unsigned		n;		/* members */
	struct acpi_notify_listener *listener;
} acpi_chain __cacheline_aligned;

static bool	linux_acpi_notify(void *, const char *, ACPI_HANDLE,
		    uint32_t);

static int
acpi_chain_init(void)
{

	mutex_init(&acpi_chain.listen_lock, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&acpi_chain.lock, MUTEX_DEFAULT, IPL_NONE);
	PSLIST_INIT(&acpi_chain.list);
	return 0;
}

static void
acpi_chain_ensure(void)
{
	static ONCE_DECL(once);

	RUN_ONCE(&once, acpi_chain_init);
}

int
register_acpi_notifier(struct notifier_block *nb)
{

	acpi_chain_ensure();
	PSLIST_ENTRY_INIT(nb, nb_entry);
	mutex_enter(&acpi_chain.listen_lock);
	mutex_enter(&acpi_chain.lock);
	PSLIST_WRITER_INSERT_HEAD(&acpi_chain.list, nb, nb_entry);
	acpi_chain.n++;
	mutex_exit(&acpi_chain.lock);
	if (acpi_chain.listener == NULL) {
		acpi_chain.listener = acpi_notify_listen(linux_acpi_notify,
		    NULL);
	}
	mutex_exit(&acpi_chain.listen_lock);
	return 0;
}

/*
 * As on Linux, a block that is not on the chain is not an error the
 * caller must avoid: drivers that fail to attach unregister what they
 * may not have registered yet.
 */
int
unregister_acpi_notifier(struct notifier_block *nb)
{
	struct acpi_notify_listener *listener = NULL;
	struct notifier_block *it;

	acpi_chain_ensure();
	mutex_enter(&acpi_chain.listen_lock);
	mutex_enter(&acpi_chain.lock);
	PSLIST_WRITER_FOREACH(it, &acpi_chain.list, struct notifier_block,
	    nb_entry) {
		if (it == nb)
			break;
	}
	if (it == NULL) {
		mutex_exit(&acpi_chain.lock);
		mutex_exit(&acpi_chain.listen_lock);
		return -ENOENT;
	}
	PSLIST_WRITER_REMOVE(nb, nb_entry);
	if (--acpi_chain.n == 0) {
		listener = acpi_chain.listener;
		acpi_chain.listener = NULL;
	}
	mutex_exit(&acpi_chain.lock);
	/*
	 * Without lock: removing the listener waits for calls of it in
	 * progress, which take lock.
	 */
	if (listener != NULL)
		acpi_notify_unlisten(listener);
	mutex_exit(&acpi_chain.listen_lock);
	PSLIST_ENTRY_DESTROY(nb, nb_entry);
	return 0;
}

/* Whether the kernel's ACPI notifies reach the chain (tests).  */
bool
linux_acpi_listening(void)
{
	bool listening;

	acpi_chain_ensure();
	mutex_enter(&acpi_chain.listen_lock);
	listening = acpi_chain.listener != NULL;
	mutex_exit(&acpi_chain.listen_lock);
	return listening;
}

/*
 * Hand an ACPI event to the chain, as Linux's ACPI drivers do: class
 * names the driver ("video", "ac_adapter"), type is the notify value.
 */
int
acpi_notifier_call_chain(const char *class, const char *bus_id,
    uint32_t type, uint32_t data)
{
	struct acpi_bus_event event;
	struct notifier_block *nb;
	int ret = NOTIFY_DONE;

	memset(&event, 0, sizeof(event));
	strlcpy(event.device_class, class, sizeof(event.device_class));
	strlcpy(event.bus_id, bus_id, sizeof(event.bus_id));
	event.type = type;
	event.data = data;

	acpi_chain_ensure();
	mutex_enter(&acpi_chain.lock);
	PSLIST_WRITER_FOREACH(nb, &acpi_chain.list, struct notifier_block,
	    nb_entry) {
		ret = (*nb->notifier_call)(nb, 0, &event);
		if (ret & NOTIFY_STOP_MASK)
			break;
	}
	mutex_exit(&acpi_chain.lock);
	return notifier_to_errno(ret);
}

/*
 * The listener: the chain hears the notifies of the kernel's ACPI
 * drivers, acpivga's as the "video" class, acpiacad's as "ac_adapter",
 * with the device's name as the bus id, like Linux's video and AC
 * drivers.  A notifier that returns NOTIFY_BAD consumed the event.
 */
static bool
linux_acpi_notify(void *arg __unused, const char *class, ACPI_HANDLE handle,
    uint32_t notify)
{
	char bus_id[5];		/* a name segment and its NUL */
	ACPI_BUFFER buf = { .Length = sizeof(bus_id), .Pointer = bus_id };
	bool consumed;

	if (ACPI_FAILURE(AcpiGetName(handle, ACPI_SINGLE_NAME, &buf)))
		bus_id[0] = '\0';
	/* boot -x: each notify Linux drivers are given.  */
	aprint_debug("linux acpi: %s %s notify 0x%02x\n", class, bus_id,
	    notify);
	consumed = acpi_notifier_call_chain(class, bus_id, notify, 0) != 0;
	aprint_debug("linux acpi: %s %s notify 0x%02x %s\n", class, bus_id,
	    notify, consumed ? "consumed" : "passed on");
	return consumed;
}

void
linux_acpi_init(void)
{

	acpi_chain_ensure();
}

void
linux_acpi_fini(void)
{

	KASSERTMSG(acpi_chain.n == 0, "%u ACPI notifiers left", acpi_chain.n);
	KASSERT(acpi_chain.listener == NULL);
}
