/*	$NetBSD: drmfb.c,v 1.16 2022/09/01 17:54:47 riastradh Exp $	*/

/*-
 * Copyright (c) 2014 The NetBSD Foundation, Inc.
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

/*
 * drmfb: the console bridge.  A DRM client keeps a framebuffer on the
 * display -- DRM's fbdev emulation (register_framebuffer,
 * drm_fb_netbsd.c) or the wscons console client (drm_console.c) -- and
 * attaches a drmfb under the driver's device (attribute drmfbbus): a
 * genfb, so a wsdisplay with vcons screens, drawing into it.
 *
 *  - Damage: what the console draws is reported to the client, which
 *    gets it onto the display (copies a shadow, flushes a dirty
 *    framebuffer); see <drm/drmfb.h>.
 *  - Console: if the firmware console was on this device (property
 *    is_console, set by MD code for the console's display function),
 *    the drmfb takes it over.  The firmware's genfb was evicted before
 *    the driver attached (linux_pci_driver_register) or the early
 *    console quiesced when it probed (aperture_remove_conflicting_*).
 *  - Mode: switching wscons back to text mode has the client restore
 *    its mode, as fbcon does on a VT switch; blanking is display power.
 *  - Size: the client may move the console to a new framebuffer
 *    (drmfb_retarget), and the screens re-lay out on it.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: drmfb.c,v 1.16 2022/09/01 17:54:47 riastradh Exp $");

#include <sys/types.h>
#include <sys/param.h>
#include <sys/bus.h>
#include <sys/device.h>
#include <sys/kernel.h>

#include <dev/wscons/wsconsio.h>
#include <dev/wscons/wsdisplayvar.h>
#include <dev/wsfb/genfbvar.h>

#include <drm/drm_client.h>
#include <drm/drm_connector.h>
#include <drm/drm_device.h>
#include <drm/drm_drv.h>
#include <drm/drm_modes.h>
#include <drm/drmfb.h>

#include <linux/aperture.h>
#include <linux/pci.h>

struct drmfb_softc {
	struct genfb_softc	sc_genfb;	/* first: genfb requires it */
	const struct drmfb_ops	*sc_ops;
	void			*sc_cookie;
	void			**sc_selfp;
	struct drm_device	*sc_drm;	/* or NULL */
	struct genfb_mode_callback sc_modecb;
};

static int	drmfb_match(device_t, cfdata_t, void *);
static void	drmfb_attach(device_t, device_t, void *);
static int	drmfb_detach(device_t, int);

CFATTACH_DECL_NEW(drmfb, sizeof(struct drmfb_softc),
    drmfb_match, drmfb_attach, drmfb_detach, NULL);

static int	drmfb_genfb_ioctl(void *, void *, unsigned long, void *, int,
		    struct lwp *);
static paddr_t	drmfb_genfb_mmap(void *, void *, off_t, int);
static void	drmfb_genfb_damage(void *, int, int, int, int);
static bool	drmfb_genfb_setmode(struct genfb_softc *, int);

static int
drmfb_match(device_t parent, cfdata_t cf, void *aux)
{

	return 1;
}

static void
drmfb_attach(device_t parent, device_t self, void *aux)
{
	struct drmfb_softc *const sc = device_private(self);
	const struct drmfb_attach_args *const dfa = aux;
	const prop_dictionary_t dict = device_properties(self);
	struct drm_connector_list_iter conn_iter;
	struct drm_connector *connector;
	static const struct genfb_ops zero_genfb_ops;
	struct genfb_ops genfb_ops = zero_genfb_ops;
	bool is_console = false;

	sc->sc_genfb.sc_dev = self;
	sc->sc_ops = dfa->dfa_ops;
	sc->sc_cookie = dfa->dfa_cookie;
	sc->sc_drm = dfa->dfa_dev;

	aprint_naive("\n");
	aprint_normal(": framebuffer\n");

	prop_dictionary_set_uint32(dict, "width", dfa->dfa_width);
	prop_dictionary_set_uint32(dict, "height", dfa->dfa_height);
	prop_dictionary_set_uint8(dict, "depth", dfa->dfa_depth);
	prop_dictionary_set_uint16(dict, "linebytes", dfa->dfa_stride);
	prop_dictionary_set_uint64(dict, "address", 0);	/* no fixed pa */
	CTASSERT(sizeof(uintptr_t) <= sizeof(uint64_t));
	prop_dictionary_set_uint64(dict, "virtual_address",
	    (uint64_t)(uintptr_t)dfa->dfa_vaddr);
	/* Device memory reads slowly: rasops reads a copy instead.  */
	prop_dictionary_set_bool(dict, "enable_shadowfb", dfa->dfa_iomem);
	prop_dictionary_set_bool(dict, "is_bgr", dfa->dfa_bgr);
	sc->sc_modecb.gmc_setmode = drmfb_genfb_setmode;
	prop_dictionary_set_uint64(dict, "mode_callback",
	    (uint64_t)(uintptr_t)&sc->sc_modecb);
	if (dfa->dfa_brightness != NULL)
		prop_dictionary_set_uint64(dict, "brightness_callback",
		    (uint64_t)(uintptr_t)dfa->dfa_brightness);

	/*
	 * The console, if the firmware's was on this device, or nobody
	 * claimed it (linux_console_claim: for this driver, or any), and
	 * no other display holds it.
	 */
	if ((device_getprop_bool(parent, "is_console") ||
		linux_console_claim(dfa->dfa_dev != NULL ?
		    dfa->dfa_dev->driver->name : NULL)) &&
	    wsdisplay_cnquiesce())
		is_console = true;
	prop_dictionary_set_bool(dict, "is_console", is_console);

	/* The first EDID, for genfb's choice of font size.  */
	if (dfa->dfa_dev != NULL) {
		drm_connector_list_iter_begin(dfa->dfa_dev, &conn_iter);
		drm_client_for_each_connector_iter(connector, &conn_iter) {
			struct drm_property_blob *edid =
			    connector->edid_blob_ptr;

			if (edid && edid->length) {
				prop_dictionary_set_data(dict, "EDID",
				    edid->data, edid->length);
				break;
			}
		}
		drm_connector_list_iter_end(&conn_iter);
	}

	genfb_init(&sc->sc_genfb);
	genfb_ops.genfb_ioctl = drmfb_genfb_ioctl;
	genfb_ops.genfb_mmap = drmfb_genfb_mmap;
	genfb_ops.genfb_damage = drmfb_genfb_damage;

	if (genfb_attach(&sc->sc_genfb, &genfb_ops) != 0) {
		aprint_error_dev(self, "genfb_attach failed\n");
		return;
	}
	sc->sc_selfp = dfa->dfa_self;
	if (sc->sc_selfp != NULL)
		*sc->sc_selfp = self;

	/*
	 * Nothing of its own to suspend: the DRM driver above suspends
	 * the GPU and restores the console's mode on resume.  Without a
	 * registration, pmf would refuse to suspend the GPU at all.
	 */
	if (!pmf_device_register(self, NULL, NULL))
		aprint_error_dev(self, "couldn't establish power handler\n");
}

static int
drmfb_detach(device_t self, int flags)
{
	struct drmfb_softc *const sc = device_private(self);
	int error;

	error = genfb_detach(&sc->sc_genfb, flags);
	if (error)
		return error;
	(*sc->sc_ops->dfo_flush)(sc->sc_cookie);
	pmf_device_deregister(self);
	if (sc->sc_selfp != NULL && *sc->sc_selfp == self)
		*sc->sc_selfp = NULL;
	return 0;
}

int
drmfb_retarget(device_t self, void *vaddr, uint32_t width, uint32_t height,
    uint32_t stride)
{
	struct drmfb_softc *const sc = device_private(self);

	return genfb_retarget(&sc->sc_genfb, vaddr, width, height, stride);
}

static int
drmfb_genfb_ioctl(void *v, void *vs, unsigned long cmd, void *data, int flag,
    struct lwp *l)
{
	struct genfb_softc *const genfb = v;
	struct drmfb_softc *const sc = container_of(genfb, struct drmfb_softc,
	    sc_genfb);

	switch (cmd) {
	/*
	 * Screen blanking, as display power on or off.  Backlight and
	 * brightness are WSDISPLAYIO_{GET,SET}PARAM.
	 */
	case WSDISPLAYIO_GVIDEO:
		/* XXX Can't really determine a single answer here.  */
		*(int *)data = WSDISPLAYIO_VIDEO_ON;
		return 0;
	case WSDISPLAYIO_SVIDEO:
		if (sc->sc_ops->dfo_blank != NULL)
			(*sc->sc_ops->dfo_blank)(sc->sc_cookie,
			    *(const int *)data != WSDISPLAYIO_VIDEO_OFF);
		return 0;
	case WSDISPLAYIO_GET_BUSID: {
		struct wsdisplayio_bus_id *const id = data;
		struct pci_dev *pdev;

		if (sc->sc_drm == NULL || !dev_is_pci(sc->sc_drm->dev))
			return EPASSTHROUGH;
		pdev = to_pci_dev(sc->sc_drm->dev);
		id->bus_type = WSDISPLAYIO_BUS_PCI;
		id->ubus.pci.domain = pci_domain_nr(pdev->bus);
		id->ubus.pci.bus = pdev->bus->number;
		id->ubus.pci.device = PCI_SLOT(pdev->devfn);
		id->ubus.pci.function = PCI_FUNC(pdev->devfn);
		return 0;
	}
	default:
		return EPASSTHROUGH;
	}
}

/*
 * Mapping the framebuffer to user space (X's wsfb driver) is not
 * offered: a shadow would need deferred-I/O tracking of the writes.
 * Graphics go through DRM itself.
 */
static paddr_t
drmfb_genfb_mmap(void *v, void *vs, off_t offset, int prot)
{

	return -1;
}

/* The console drew there: the client gets it onto the display.  */
static void
drmfb_genfb_damage(void *cookie, int x, int y, int w, int h)
{
	struct genfb_softc *const genfb = cookie;
	struct drmfb_softc *const sc = container_of(genfb, struct drmfb_softc,
	    sc_genfb);

	if (x < 0) {
		w += x;
		x = 0;
	}
	if (y < 0) {
		h += y;
		y = 0;
	}
	w = MIN(w, genfb->sc_width - x);
	h = MIN(h, genfb->sc_height - y);
	if (w <= 0 || h <= 0)
		return;
	(*sc->sc_ops->dfo_damage)(sc->sc_cookie, x, y, w, h);
}

/* Back to text: the client shows its framebuffer again.  */
static bool
drmfb_genfb_setmode(struct genfb_softc *genfb, int mode)
{
	struct drmfb_softc *const sc = container_of(genfb, struct drmfb_softc,
	    sc_genfb);

	if (mode == WSDISPLAYIO_MODE_EMUL && sc->sc_ops->dfo_restore != NULL)
		(*sc->sc_ops->dfo_restore)(sc->sc_cookie);
	return true;
}
