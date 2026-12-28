/* $NetBSD: ti_lcdc.c,v 1.16 2026/12/20 12:58:51 jmcneill Exp $ */

/*-
 * Copyright (c) 2019 Jared D. McNeill <jmcneill@invisible.ca>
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include "opt_wsdisplay_compat.h"

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: ti_lcdc.c,v 1.16 2026/12/20 12:58:51 jmcneill Exp $");

/*
 * The AM335x LCD controller: one CRTC scanning out one framebuffer to
 * an encoder (here the TDA19988 HDMI transmitter, a bridge attached
 * through the device tree's port).  Buffers are DRM's DMA GEM objects
 * (one physically contiguous allocation each), the console DRM's fbdev
 * client on them, shown by drmfb(4).  The controller's interrupts are
 * not used: there are no vblank events, and page flips complete at
 * once.
 */

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/device.h>
#include <sys/kernel.h>
#include <sys/systm.h>

#include <dev/fdt/fdtvar.h>
#include <dev/fdt/fdt_port.h>

#include <arm/ti/ti_prcm.h>
#include <arm/ti/ti_lcdc.h>
#include <arm/ti/ti_lcdcreg.h>

#include <linux/device.h>
#include <linux/dma-mapping.h>

#include <drm/clients/drm_client_setup.h>
#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_fb_dma_helper.h>
#include <drm/drm_fbdev_dma.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_gem_dma_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_mode_config.h>
#include <drm/drm_modeset_helper_vtables.h>
#include <drm/drm_vblank.h>

#define	TILCDC_MAX_WIDTH	2048
#define	TILCDC_MAX_HEIGHT	2048

static const struct device_compatible_entry compat_data[] = {
	{ .compat = "ti,am33xx-tilcdc" },
	DEVICE_COMPAT_EOL
};

enum {
	TILCDC_PORT_OUTPUT = 0,
};

static int	tilcdc_match(device_t, cfdata_t, void *);
static void	tilcdc_attach(device_t, device_t, void *);

DEFINE_DRM_GEM_DMA_FOPS(tilcdc_fops);

static const struct drm_driver tilcdc_driver = {
	.driver_features = DRIVER_MODESET | DRIVER_ATOMIC | DRIVER_GEM,
	.fops = &tilcdc_fops,
	DRM_GEM_DMA_DRIVER_OPS,
	DRM_FBDEV_DMA_DRIVER_OPS,

	.name = __UNCONST(DRIVER_NAME),	/* char * in DRM 7.3 */
	.desc = __UNCONST(DRIVER_DESC),
	.major = DRIVER_MAJOR,
	.minor = DRIVER_MINOR,
	.patchlevel = DRIVER_PATCHLEVEL,
};

static const struct drm_mode_config_funcs tilcdc_mode_config_funcs = {
	.fb_create = drm_gem_fb_create,
	.atomic_check = drm_atomic_helper_check,
	.atomic_commit = drm_atomic_helper_commit,
};

CFATTACH_DECL_NEW(ti_lcdc, sizeof(struct tilcdc_softc),
	tilcdc_match, tilcdc_attach, NULL, NULL);

/* Plane: the one framebuffer the controller's DMA engine reads.  */

static int
tilcdc_plane_atomic_check(struct drm_plane *plane,
    struct drm_atomic_commit *commit)
{
	struct drm_plane_state *state =
	    drm_atomic_get_new_plane_state(commit, plane);
	struct drm_crtc_state *crtc_state;

	if (state->crtc == NULL)
		return 0;

	crtc_state = drm_atomic_get_new_crtc_state(commit, state->crtc);
	if (IS_ERR(crtc_state))
		return PTR_ERR(crtc_state);

	/* No scaling, no positioning: the plane covers the CRTC.  */
	return drm_atomic_helper_check_plane_state(state, crtc_state,
	    DRM_PLANE_NO_SCALING, DRM_PLANE_NO_SCALING, false, false);
}

static void
tilcdc_plane_atomic_update(struct drm_plane *plane,
    struct drm_atomic_commit *commit)
{
	struct tilcdc_softc * const sc = to_tilcdc_softc(plane, sc_plane);
	struct drm_plane_state *state = plane->state;
	struct drm_framebuffer *fb = state->fb;

	/* The address at the source rectangle's top left.  */
	const dma_addr_t paddr = drm_fb_dma_get_gem_addr(fb, state, 0);
	const u_int lines = drm_rect_height(&state->src) >> 16;

	/* Framebuffer start and end (inclusive) addresses.  */
	WR4(sc, LCD_LCDDMA_FB0_BASE, (uint32_t)paddr);
	WR4(sc, LCD_LCDDMA_FB0_CEILING,
	    (uint32_t)(paddr + (dma_addr_t)fb->pitches[0] * lines - 1));
}

static const struct drm_plane_helper_funcs tilcdc_plane_helper_funcs = {
	.atomic_check = tilcdc_plane_atomic_check,
	.atomic_update = tilcdc_plane_atomic_update,
};

static const struct drm_plane_funcs tilcdc_plane_funcs = {
	.update_plane = drm_atomic_helper_update_plane,
	.disable_plane = drm_atomic_helper_disable_plane,
	.destroy = drm_plane_cleanup,
	.reset = drm_atomic_helper_plane_reset,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_plane_destroy_state,
};

static const uint64_t tilcdc_modifiers[] = {
	DRM_FORMAT_MOD_LINEAR,
	DRM_FORMAT_MOD_INVALID
};

/* CRTC: timing generator and pixel clock.  */

static int
tilcdc_crtc_atomic_check(struct drm_crtc *crtc,
    struct drm_atomic_commit *commit)
{
	struct drm_crtc_state *state = drm_atomic_get_new_crtc_state(commit,
	    crtc);
	const bool enabled = state->plane_mask & drm_plane_mask(crtc->primary);

	/* The controller cannot scan out without its framebuffer.  */
	if (enabled != state->enable)
		return -EINVAL;

	return drm_atomic_add_affected_planes(commit, crtc);
}

static void
tilcdc_crtc_atomic_enable(struct drm_crtc *crtc,
    struct drm_atomic_commit *commit)
{
	struct tilcdc_softc * const sc = to_tilcdc_softc(crtc, sc_crtc);
	const struct drm_display_mode *mode = &crtc->state->adjusted_mode;
	u_int clk_div, div;
	int diff, best_diff;
	uint32_t val;

	const u_int hspw = mode->crtc_hsync_end - mode->crtc_hsync_start;
	const u_int hbp = mode->crtc_htotal - mode->crtc_hsync_end;
	const u_int hfp = mode->crtc_hsync_start - mode->crtc_hdisplay;
	const u_int vspw = mode->crtc_vsync_end - mode->crtc_vsync_start;
	const u_int vbp = mode->crtc_vtotal - mode->crtc_vsync_end;
	const u_int vfp = mode->crtc_vsync_start - mode->crtc_vdisplay;

	const u_int rate = clk_get_rate(sc->sc_clk);

	/* The divider giving the pixel clock nearest the mode's.  */
	clk_div = 2;
	best_diff = -1;
	for (div = 2; div < 255; div++) {
		const int pixel_clock = (rate / div) / 1000;
		diff = abs(mode->crtc_clock - pixel_clock);
		if (best_diff == -1 || diff < best_diff) {
			best_diff = diff;
			clk_div = div;
		}
	}

	val = CTRL_RASTER_MODE |
	      (clk_div << CTRL_DIV_SHIFT);
	WR4(sc, LCD_CTRL, val);

	val = RASTER_TIMING_0_HFP(hfp) |
	      RASTER_TIMING_0_HBP(hbp) |
	      RASTER_TIMING_0_HSW(hspw) |
	      RASTER_TIMING_0_PPL(mode->hdisplay);
	WR4(sc, LCD_RASTER_TIMING_0, val);

	val = RASTER_TIMING_1_VFP(vfp) |
	      RASTER_TIMING_1_VBP(vbp) |
	      RASTER_TIMING_1_VSW(vspw) |
	      RASTER_TIMING_1_LPP(mode->vdisplay);
	WR4(sc, LCD_RASTER_TIMING_1, val);

	val = RASTER_TIMING_2_HFP(hfp) |
	      RASTER_TIMING_2_HBP(hbp) |
	      RASTER_TIMING_2_HSW(hspw) |
	      RASTER_TIMING_2_LPP(mode->vdisplay);
	/* XXX TDA HDMI TX */
	val |= RASTER_TIMING_2_IPC;
	val |= RASTER_TIMING_2_PHSVS;
	val |= RASTER_TIMING_2_PHSVS_RISE;
	val |= RASTER_TIMING_2_ACB(255);
	val |= RASTER_TIMING_2_ACBI(0);
	WR4(sc, LCD_RASTER_TIMING_2, val);

	val = (4 << LCDDMA_CTRL_BURST_SIZE_SHIFT) |
	      (0 << LCDDMA_CTRL_TH_FIFO_RDY_SHIFT) |
	      LCDDMA_CTRL_FB0_ONLY;
	WR4(sc, LCD_LCDDMA_CTRL, val);

	/* XXX TDA HDMI TX */
	val = RASTER_CTRL_LCDTFT |
	      RASTER_CTRL_TFT24 |
	      RASTER_CTRL_TFT24_UNPACKED |
	      RASTER_CTRL_REQDLY(0x80) |
	      RASTER_CTRL_PALMODE_DATA_ONLY;
	WR4(sc, LCD_RASTER_CTRL, val);

	/*
	 * Start the clocks and the raster.  The framebuffer address is
	 * written by the plane's update, which the commit runs after
	 * this (drm_atomic_helper_commit_tail: modeset enables, then
	 * planes).  The DMA engine latches it at the next frame.
	 */
	WR4(sc, LCD_CLKC_ENABLE, CLKC_ENABLE_DMA | CLKC_ENABLE_CORE);
	WR4(sc, LCD_CLKC_RESET, CLKC_RESET_MAIN);
	delay(100);
	WR4(sc, LCD_CLKC_RESET, 0);

	val = RD4(sc, LCD_RASTER_CTRL);
	WR4(sc, LCD_RASTER_CTRL, val | RASTER_CTRL_LCDEN);
}

static void
tilcdc_crtc_atomic_disable(struct drm_crtc *crtc,
    struct drm_atomic_commit *commit)
{
	struct tilcdc_softc * const sc = to_tilcdc_softc(crtc, sc_crtc);
	uint32_t val;

	val = RD4(sc, LCD_RASTER_CTRL);
	WR4(sc, LCD_RASTER_CTRL, val & ~RASTER_CTRL_LCDEN);
	WR4(sc, LCD_CLKC_ENABLE, 0);
}

static void
tilcdc_crtc_atomic_flush(struct drm_crtc *crtc,
    struct drm_atomic_commit *commit)
{
	struct drm_pending_vblank_event *event = crtc->state->event;

	/*
	 * No vblank interrupt: the commit is done once the registers are
	 * written (the hardware takes them at the next frame).  Without
	 * drm_vblank_init, DRM stamps the event with the current time.
	 */
	if (event != NULL) {
		crtc->state->event = NULL;
		spin_lock_irq(&crtc->dev->event_lock);
		drm_crtc_send_vblank_event(crtc, event);
		spin_unlock_irq(&crtc->dev->event_lock);
	}
}

static const struct drm_crtc_helper_funcs tilcdc_crtc_helper_funcs = {
	.atomic_check = tilcdc_crtc_atomic_check,
	.atomic_enable = tilcdc_crtc_atomic_enable,
	.atomic_disable = tilcdc_crtc_atomic_disable,
	.atomic_flush = tilcdc_crtc_atomic_flush,
};

static const struct drm_crtc_funcs tilcdc_crtc_funcs = {
	.set_config = drm_atomic_helper_set_config,
	.destroy = drm_crtc_cleanup,
	.page_flip = drm_atomic_helper_page_flip,
	.reset = drm_atomic_helper_crtc_reset,
	.atomic_duplicate_state = drm_atomic_helper_crtc_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_crtc_destroy_state,
};

/*
 * Encoder: the controller's parallel RGB output, which the bridge on
 * the output port (the HDMI transmitter) attaches to.
 */

static const struct drm_encoder_funcs tilcdc_encoder_funcs = {
	.destroy = drm_encoder_cleanup,
};

/*
 * Activating the output endpoint makes the plane, CRTC and encoder,
 * then activates the remote end, which attaches its bridge to the
 * encoder (tilcdc_ep_get_data).
 */
static int
tilcdc_ep_activate(device_t dev, struct fdt_endpoint *ep, bool activate)
{
	struct tilcdc_softc * const sc = device_private(dev);
	struct drm_device *ddev = sc->sc_ddev;
	const char *br_wiring;
	uint32_t format;
	int error;

	if (!activate)
		return EINVAL;

	WR4(sc, LCD_SYSCONFIG, SYSCONFIG_STANDBY_SMART | SYSCONFIG_IDLE_SMART);

	/*
	 * With red and blue wired straight through to the transmitter,
	 * the controller's 32-bit pixels are XBGR.
	 */
	br_wiring = fdtbus_get_string(sc->sc_phandle, "blue-and-red-wiring");
	if (br_wiring != NULL && strcmp(br_wiring, "straight") == 0)
		format = DRM_FORMAT_XBGR8888;
	else
		format = DRM_FORMAT_XRGB8888;

	error = drm_universal_plane_init(ddev, &sc->sc_plane, 0x1,
	    &tilcdc_plane_funcs, &format, 1, tilcdc_modifiers,
	    DRM_PLANE_TYPE_PRIMARY, NULL);
	if (error) {
		aprint_error_dev(dev, "couldn't initialize plane: %d\n", error);
		return ENXIO;
	}
	drm_plane_helper_add(&sc->sc_plane, &tilcdc_plane_helper_funcs);

	error = drm_crtc_init_with_planes(ddev, &sc->sc_crtc, &sc->sc_plane,
	    NULL, &tilcdc_crtc_funcs, NULL);
	if (error) {
		aprint_error_dev(dev, "couldn't initialize CRTC: %d\n", error);
		return ENXIO;
	}
	drm_crtc_helper_add(&sc->sc_crtc, &tilcdc_crtc_helper_funcs);

	sc->sc_encoder.possible_crtcs = drm_crtc_mask(&sc->sc_crtc);
	error = drm_encoder_init(ddev, &sc->sc_encoder, &tilcdc_encoder_funcs,
	    DRM_MODE_ENCODER_TMDS, NULL);
	if (error) {
		aprint_error_dev(dev, "couldn't initialize encoder: %d\n",
		    error);
		return ENXIO;
	}

	return fdt_endpoint_activate(ep, activate);
}

static void *
tilcdc_ep_get_data(device_t dev, struct fdt_endpoint *ep)
{
	struct tilcdc_softc * const sc = device_private(dev);

	return &sc->sc_encoder;
}

/* Bring up mode setting through the output port.  */
static int
tilcdc_modeset_init(struct tilcdc_softc *sc)
{
	struct drm_device *ddev = sc->sc_ddev;
	struct fdt_endpoint *ep;
	int error;

	error = drmm_mode_config_init(ddev);
	if (error)
		return error;
	ddev->mode_config.min_width = 0;
	ddev->mode_config.min_height = 0;
	ddev->mode_config.max_width = TILCDC_MAX_WIDTH;
	ddev->mode_config.max_height = TILCDC_MAX_HEIGHT;
	ddev->mode_config.funcs = &tilcdc_mode_config_funcs;

	ep = fdt_endpoint_get_from_index(&sc->sc_ports, TILCDC_PORT_OUTPUT, 0);
	if (ep == NULL) {
		aprint_error_dev(sc->sc_dev, "couldn't find endpoint\n");
		return -ENXIO;
	}
	error = fdt_endpoint_activate_direct(ep, true);
	if (error != 0) {
		aprint_error_dev(sc->sc_dev,
		    "couldn't activate endpoint: %d\n", error);
		return -ENXIO;
	}

	drm_mode_config_reset(ddev);
	return 0;
}

static int
tilcdc_match(device_t parent, cfdata_t cf, void *aux)
{
	struct fdt_attach_args * const faa = aux;

	return of_compatible_match(faa->faa_phandle, compat_data);
}

static void
tilcdc_attach(device_t parent, device_t self, void *aux)
{
	struct tilcdc_softc * const sc = device_private(self);
	struct fdt_attach_args * const faa = aux;
	const int phandle = faa->faa_phandle;
	bus_addr_t addr;
	bus_size_t size;
	int error;

	if (device_getprop_bool(self, "disabled")) {
		aprint_normal(": TI LCDC (disabled)\n");
		return;
	}

#ifdef WSDISPLAY_MULTICONS
	device_setprop_bool(self, "is_console", true);
#endif

	if (fdtbus_get_reg(phandle, 0, &addr, &size) != 0) {
		aprint_error(": couldn't get registers\n");
		return;
	}

	sc->sc_dev = self;
	sc->sc_phandle = faa->faa_phandle;
	sc->sc_dmat = faa->faa_dmat;
	sc->sc_bst = faa->faa_bst;
	if (bus_space_map(sc->sc_bst, addr, size, 0, &sc->sc_bsh) != 0) {
		aprint_error(": couldn't map registers\n");
		return;
	}
	sc->sc_clk = ti_prcm_get_hwmod(phandle, 0);
	if (sc->sc_clk == NULL || clk_enable(sc->sc_clk) != 0) {
		aprint_error(": couldn't enable module\n");
		return;
	}

	aprint_naive("\n");
	aprint_normal(": TI LCDC\n");

	sc->sc_ports.dp_ep_activate = tilcdc_ep_activate;
	sc->sc_ports.dp_ep_get_data = tilcdc_ep_get_data;
	fdt_ports_register(&sc->sc_ports, self, phandle, EP_DRM_ENCODER);

	/* DRM's parent: a Linux device standing for this one.  */
	sc->sc_ldev = linux_device_bsddev_create(self, sc->sc_dmat);
	if (sc->sc_ldev == NULL ||
	    dma_coerce_mask_and_coherent(sc->sc_ldev, DMA_BIT_MASK(32)) != 0) {
		aprint_error_dev(self, "couldn't set up DMA\n");
		return;
	}

	sc->sc_ddev = drm_dev_alloc(&tilcdc_driver, sc->sc_ldev);
	if (IS_ERR(sc->sc_ddev)) {
		aprint_error_dev(self, "couldn't allocate DRM device\n");
		sc->sc_ddev = NULL;
		return;
	}
	sc->sc_ddev->dev_private = sc;

	error = tilcdc_modeset_init(sc);
	if (error) {
		aprint_error_dev(self, "couldn't set up mode setting: %d\n",
		    error);
		return;
	}

	error = drm_dev_register(sc->sc_ddev, 0);
	if (error) {
		aprint_error_dev(self, "couldn't register DRM device: %d\n",
		    error);
		return;
	}
	sc->sc_dev_registered = true;

	aprint_normal_dev(self, "initialized %s %d.%d.%d on minor %d\n",
	    tilcdc_driver.name, tilcdc_driver.major, tilcdc_driver.minor,
	    tilcdc_driver.patchlevel, sc->sc_ddev->primary->index);

	/* The console: DRM's fbdev client, shown by drmfb(4).  */
	drm_client_setup(sc->sc_ddev, NULL);
}
