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
 * Taking the display over from the firmware's framebuffer.
 *
 * On Linux, a GPU driver's probe first removes the drivers using the
 * firmware framebuffer in its memory (efifb, simpledrm), so they stop
 * drawing into memory the GPU driver is about to reuse, and fbcon moves
 * to the GPU driver's fbdev.  Here the firmware framebuffer is genfb,
 * and the console may still be x86's early console, which no device
 * has attached yet:
 *
 *  - A driver module loaded after boot finds genfb attached to the PCI
 *    functions it drives, and could not attach at all: before its
 *    devices attach, linux_pci_evict_firmware_fb detaches those genfbs
 *    (forcibly, so a console display lets the console go).
 *  - A driver attached at boot won the match over genfb; when it
 *    probes, aperture_remove_conflicting_pci_devices stops the early
 *    console (wsdisplay_cnquiesce) and detaches any genfb elsewhere
 *    whose framebuffer lies in its memory.
 *
 * Either way the device keeps the is_console property MD code gives the
 * console's display function, and the driver's drmfb becomes the
 * console (drm2/drm/drmfb.c).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/device.h>
#include <sys/lwp.h>
#include <sys/systm.h>

#include <dev/pci/pcireg.h>
#include <dev/pci/pcivar.h>
#include <dev/pci/genfb_pcivar.h>
#include <dev/wscons/wsdisplayvar.h>

#include <linux/aperture.h>
#include <linux/pci.h>

#define	EVICT_MAX	8

/*
 * Detach devs[0..n), firmware framebuffers, for name.  If one carried
 * the console, heir (the taking driver's device, if known) inherits it:
 * its drmfb becomes the console.  MD code gave the console's properties
 * to one PCI display function, which need not be the one whose memory
 * holds the framebuffer (with several display devices).
 */
static bool
evict(device_t *devs, int n, const char *name, device_t heir)
{
	int i, error;
	bool console, had_console = false;

	for (i = 0; i < n; i++) {
		console = device_getprop_bool(devs[i], "is_console");
		aprint_normal_dev(devs[i], "%s takes over the display%s\n",
		    name, console ? " and the console" : "");
		error = config_detach(devs[i], DETACH_FORCE);
		if (error) {
			aprint_error("%s: unable to detach: %d\n",
			    name, error);
			continue;
		}
		if (console && heir != NULL)
			device_setprop_bool(heir, "is_console", true);
		had_console |= console;
	}
	return had_console;
}

/*
 * A console nobody claimed.  The firmware's console display goes to
 * the driver of the function MD code marked is_console; that device's
 * drmfb takes the console when it attaches.  But that device may have
 * no display to show (a discrete GPU in a laptop whose panel hangs off
 * the integrated one): once its driver attached without a console, the
 * console is unclaimed, and the next drmfb to attach takes it, as fbcon
 * goes to the first framebuffer on Linux.
 *
 * Without such a function (a platform display, as on most arm boards)
 * the console is unclaimed for the driver that removed the firmware
 * framebuffer it was drawn on: only that driver's drmfb may take it,
 * whichever display attaches first.
 */
static volatile bool linux_console_unclaimed;
static char linux_console_heir[32];	/* driver name; empty: any */
static u_int linux_console_heir_set;	/* generation of the last heir */
static struct lwp *linux_console_heir_lwp;	/* the thread that named it */

/*
 * linux_console_unclaim()
 *
 *	The device that inherited the console finished attaching; if no
 *	display took the console, the next drmfb may.
 */
void
linux_console_unclaim(void)
{

	linux_console_heir[0] = '\0';
	linux_console_unclaimed = true;
}

/*
 * The console was on a firmware framebuffer driver name removed, and
 * no PCI display function carries it (is_console, from MD code, or
 * inherited from an evicted genfb): name's drmfb takes it.
 */
static void
linux_console_unclaim_for(const char *name)
{
	deviter_t di;
	device_t d;

	KASSERT(KERNEL_LOCKED_P());
	for (d = deviter_first(&di, DEVITER_F_ROOT_FIRST); d != NULL;
	     d = deviter_next(&di)) {
		if (device_parent(d) == NULL ||
		    !device_is_a(device_parent(d), "pci"))
			continue;
		if (device_getprop_bool(d, "is_console"))
			break;
	}
	deviter_release(&di);
	if (d != NULL)
		return;
	strlcpy(linux_console_heir, name, sizeof(linux_console_heir));
	linux_console_heir_lwp = curlwp;
	atomic_store_relaxed(&linux_console_heir_set,
	    linux_console_heir_set + 1);
	linux_console_unclaimed = true;
}

/*
 * linux_console_heir_gen(), linux_console_heir_drop(gen)
 *
 *	Around a driver's probe or bind: if it failed after it named
 *	itself the console's heir (removing the firmware framebuffer),
 *	its drmfb will not come, and any display may take the console.
 *	Only a heir named by this thread meanwhile goes: another driver
 *	probing at the same time may have named itself since.
 */
u_int
linux_console_heir_gen(void)
{

	return atomic_load_relaxed(&linux_console_heir_set);
}

void
linux_console_heir_drop(u_int gen)
{

	KERNEL_LOCK(1, NULL);
	if (linux_console_heir_set != gen &&
	    linux_console_heir_lwp == curlwp) {
		linux_console_heir[0] = '\0';
		linux_console_heir_lwp = NULL;
	}
	KERNEL_UNLOCK_ONE(NULL);
}

/*
 * linux_console_claim()
 *
 *	For a drmfb attaching on a device that did not inherit the
 *	console: true, once, if the console is unclaimed.  The caller
 *	still checks that no display holds it (wsdisplay_cnquiesce).
 */
bool
linux_console_claim(const char *name)
{

	if (!linux_console_unclaimed)
		return false;
	if (linux_console_heir[0] != '\0' &&
	    (name == NULL || strcmp(name, linux_console_heir) != 0))
		return false;
	linux_console_heir[0] = '\0';
	linux_console_unclaimed = false;
	return true;
}

/*
 * linux_pci_evict_firmware_fb(name)
 *
 *	Before the devices of the registered Linux PCI driver called name
 *	attach (module glue: after its init calls, before
 *	config_init_component): detach genfb from the PCI functions the
 *	driver would take.  True if one of them had the console.
 */
bool
linux_pci_evict_firmware_fb(const char *name)
{
	const struct pci_driver *drv;
	device_t devs[EVICT_MAX];
	deviter_t di;
	device_t d;
	int n = 0;
	bool console;

	if ((drv = linux_pci_driver_find(name)) == NULL ||
	    drv->id_table == NULL)
		return false;

	KERNEL_LOCK(1, NULL);
	for (d = deviter_first(&di, DEVITER_F_ROOT_FIRST); d != NULL;
	     d = deviter_next(&di)) {
		struct pci_genfb_softc *gsc;
		pcireg_t id, class, subsys;

		if (!device_is_a(d, "genfb") ||
		    !device_is_a(device_parent(d), "pci"))
			continue;
		gsc = device_private(d);	/* genfb_pci's softc */
		id = pci_conf_read(gsc->sc_pc, gsc->sc_pcitag, PCI_ID_REG);
		class = pci_conf_read(gsc->sc_pc, gsc->sc_pcitag,
		    PCI_CLASS_REG);
		subsys = pci_conf_read(gsc->sc_pc, gsc->sc_pcitag,
		    PCI_SUBSYS_ID_REG);
		if (!linux_pci_driver_wants(drv, PCI_VENDOR(id),
			PCI_PRODUCT(id), PCI_SUBSYS_VENDOR(subsys),
			PCI_SUBSYS_ID(subsys), class >> 8))
			continue;
		if (n < EVICT_MAX)
			devs[n++] = d;
	}
	deviter_release(&di);
	/* MD code gives the heir its props */
	console = evict(devs, n, name, NULL);
	KERNEL_UNLOCK_ONE(NULL);
	return console;
}

/*
 * aperture_remove_conflicting_devices(base, size, name)
 *
 *	Detach the firmware framebuffers (genfb) whose memory is in
 *	[base, base + size).
 */
static bool
remove_conflicting(resource_size_t base, resource_size_t size,
    const char *name, device_t heir)
{
	device_t devs[EVICT_MAX];
	deviter_t di;
	device_t d;
	int n = 0;
	bool console;

	KERNEL_LOCK(1, NULL);
	for (d = deviter_first(&di, DEVITER_F_ROOT_FIRST); d != NULL;
	     d = deviter_next(&di)) {
		uint64_t addr;

		if (!device_is_a(d, "genfb"))
			continue;
		if (!prop_dictionary_get_uint64(device_properties(d),
			"address", &addr) || addr == 0)
			continue;
		if (addr < base || addr - base >= size)
			continue;
		if (n < EVICT_MAX)
			devs[n++] = d;
	}
	deviter_release(&di);
	console = evict(devs, n, name, heir);
	KERNEL_UNLOCK_ONE(NULL);
	return console;
}

int
aperture_remove_conflicting_devices(resource_size_t base, resource_size_t size,
    const char *name)
{

	(void)remove_conflicting(base, size, name, NULL);
	return 0;
}

/*
 * aperture_remove_all_conflicting_devices(name)
 *
 *	Every firmware framebuffer goes, and the early console stops.  A
 *	console that was drawn on a firmware framebuffer (the early
 *	console, or an attached genfb's) passes to the taking driver: its
 *	drmfb takes it (platform drivers such as vc4, with no PCI function
 *	MD code could mark is_console).
 */
int
aperture_remove_all_conflicting_devices(const char *name)
{
	bool early, evicted;

	KERNEL_LOCK(1, NULL);	/* the console switch; probe runs unlocked */
	early = wsdisplay_cnearly();
	(void)wsdisplay_cnquiesce();
	KERNEL_UNLOCK_ONE(NULL);
	evicted = remove_conflicting(0, ~(resource_size_t)0, name, NULL);
	if (early || evicted) {
		KERNEL_LOCK(1, NULL);
		linux_console_unclaim_for(name);
		KERNEL_UNLOCK_ONE(NULL);
	}
	return 0;
}

/*
 * aperture_remove_conflicting_pci_devices(pdev, name)
 *
 *	For pdev's driver, first thing in its probe: if the console was
 *	on pdev, stop the early console (an attached console display was
 *	evicted before pdev attached), and detach any firmware
 *	framebuffer in pdev's memory BARs.
 */
int
aperture_remove_conflicting_pci_devices(struct pci_dev *pdev, const char *name)
{
	device_t self = pdev->dev.bsddev;
	unsigned bar;

	if (self != NULL && device_getprop_bool(self, "is_console")) {
		KERNEL_LOCK(1, NULL);	/* the console switch */
		(void)wsdisplay_cnquiesce();
		KERNEL_UNLOCK_ONE(NULL);
	}

	for (bar = 0; bar < PCI_NUM_RESOURCES && bar < 6; bar++) {
		const bus_size_t len = pci_resource_len(pdev, bar);

		if (len == 0 ||
		    !(pci_resource_flags(pdev, bar) & IORESOURCE_MEM))
			continue;
		(void)remove_conflicting(pci_resource_start(pdev, bar), len,
		    name, self);
	}
	return 0;
}
