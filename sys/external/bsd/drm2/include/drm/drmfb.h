/*	$NetBSD: drmfb.h,v 1.3 2021/12/19 12:21:30 riastradh Exp $	*/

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

#ifndef	_DRM_DRMFB_H_
#define	_DRM_DRMFB_H_

/*
 * drmfb, the console bridge (drm2/drm/drmfb.c): a genfb, so a wsdisplay
 * with vcons screens, drawing into a framebuffer a DRM client keeps on
 * the display.  Two clients attach one, at the attribute drmfbbus of
 * the DRM driver's device:
 *
 *  - DRM's fbdev emulation, through register_framebuffer
 *    (drm_fb_netbsd.c, console=fbdev);
 *  - the wscons console client (drm_console.c, console=wscons).
 *
 * The client describes the framebuffer and gives the callbacks; drmfb
 * knows nothing else of it.
 */

#include <sys/types.h>
#include <sys/device_if.h>

struct drm_device;

struct drmfb_ops {
	/*
	 * The console drew into the rectangle: get it onto the display.
	 * Called from any context the console draws in (including
	 * interrupts and ddb): no sleeping.
	 */
	void	(*dfo_damage)(void *, int, int, int, int);
	/* Screen blanking: display power on or off (may sleep).  */
	void	(*dfo_blank)(void *, bool);
	/* Back to text from graphics (X left): show the console again.  */
	void	(*dfo_restore)(void *);
	/*
	 * Nothing draws any more, drmfb is going: wait until what was
	 * drawn has reached the display.  The driver may go next, and
	 * what arrives then is lost, or worse.  (May sleep.)
	 */
	void	(*dfo_flush)(void *);
};

struct genfb_parameter_callback;

struct drmfb_attach_args {
	struct drm_device	*dfa_dev;	/* for EDID */
	const struct drmfb_ops	*dfa_ops;
	void			*dfa_cookie;
	void			*dfa_vaddr;	/* framebuffer, kernel va */
	uint32_t		dfa_width, dfa_height;
	uint32_t		dfa_stride;	/* bytes per line */
	uint8_t			dfa_depth;	/* bits per pixel */
	bool			dfa_bgr;	/* red in the low byte */
	bool			dfa_iomem;	/* device memory: draw via a shadow */
	/* The panel's brightness (wscons parameter, keys), or NULL.  */
	const struct genfb_parameter_callback	*dfa_brightness;
	/*
	 * The client's record of the drmfb: set to it once attached,
	 * back to NULL when it detaches (also when its parent detaches
	 * it first).
	 */
	void			**dfa_self;
};

/*
 * A new framebuffer for the console (the client's buffer changed size):
 * the screens re-lay out on it.  The old one stays in use until this
 * returns.
 */
int	drmfb_retarget(device_t, void *, uint32_t, uint32_t, uint32_t);

/* drm_console.c: hw.drm2.video was written.  */
void	drm_console_video_changed(void);

#endif	/* _DRM_DRMFB_H_ */
