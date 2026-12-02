/* $NetBSD: tegra_drm_mode.c,v 1.21 2021/12/19 12:44:14 riastradh Exp $ */

/*-
 * Copyright (c) 2015 Jared D. McNeill <jmcneill@invisible.ca>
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: tegra_drm_mode.c,v 1.21 2021/12/19 12:44:14 riastradh Exp $");

/*
 * Mode setting for the Tegra K1 display (see tegra_drm.c): per display
 * controller a CRTC, a primary plane (window A) and a cursor plane; the
 * HDMI transmitter as an encoder and connector.  Atomic: the CRTC's
 * timings are set with the mode (mode_set_nofb), the transmitter is
 * programmed next (the encoder's atomic_mode_set), the controller is
 * started last (atomic_enable); planes are written in between and take
 * effect at the next frame (the controller's ACT_REQ latches).
 */

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/device.h>
#include <sys/intr.h>
#include <sys/systm.h>

#include <dev/i2c/i2cvar.h>
#include <dev/i2c/ddcvar.h>

#include <arm/nvidia/tegra_reg.h>
#include <arm/nvidia/tegra_var.h>
#include <arm/nvidia/tegra_intr.h>
#include <arm/nvidia/tegra_pmcreg.h>
#include <arm/nvidia/tegra_dcreg.h>
#include <arm/nvidia/tegra_hdmireg.h>
#include <arm/nvidia/tegra_drm.h>

#include <dev/fdt/fdtvar.h>

#include <linux/dma-mapping.h>
#include <linux/hdmi.h>

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_edid.h>
#include <drm/drm_fb_dma_helper.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_gem_dma_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_mode_config.h>
#include <drm/drm_modeset_helper_vtables.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_vblank.h>

static const struct drm_mode_config_funcs tegra_mode_config_funcs = {
	.fb_create = drm_gem_fb_create,
	.atomic_check = drm_atomic_helper_check,
	.atomic_commit = drm_atomic_helper_commit,
};

static const struct tegra_hdmi_tmds_config {
	u_int		dot_clock;
	uint32_t	sor_pll0;
	uint32_t	sor_pll1;
	uint32_t	sor_lane_drive_current;
	uint32_t	pe_current;
	uint32_t	sor_io_peak_current;
	uint32_t	sor_pad_ctls0;
	uint32_t	car_plld_misc;	/* XXX unused? */
} tegra_hdmi_tmds_config[] = {
	/* 480p */
	{ 27000,      0x01003010, 0x00301b00, 0x1f1f1f1f,
	  0x00000000, 0x03030303, 0x800034bb, 0x40400820 },
	/* 720p / 1080i */
	{ 74250,      0x01003110, 0x00301500, 0x2c2c2c2c,
	  0x00000000, 0x07070707, 0x800034bb, 0x40400820 },
	/* 1080p */
	{ 148500,     0x01003310, 0x00301500, 0x2d2d2d2d,
	  0x00000000, 0x05050505, 0x800034bb, 0x40400820 },
	/* 2160p */
	{ 297000,     0x01003f10, 0x00300f00, 0x37373737,
	  0x00000000, 0x17171717, 0x800036bb, 0x40400f20 },
};

/* Latch the controller's pending register writes at the next frame.  */
static void
tegra_dc_commit(struct tegra_crtc *tegra_crtc, uint32_t update, uint32_t act)
{

	DC_WRITE(tegra_crtc, DC_CMD_STATE_CONTROL_REG, update);
	DC_WRITE(tegra_crtc, DC_CMD_STATE_CONTROL_REG, act);
}

/* Primary plane: window A.  */

static const uint32_t tegra_primary_formats[] = {
	DRM_FORMAT_XRGB8888,
	DRM_FORMAT_ARGB8888,
};

static const uint64_t tegra_modifiers[] = {
	DRM_FORMAT_MOD_LINEAR,
	DRM_FORMAT_MOD_INVALID
};

static int
tegra_primary_atomic_check(struct drm_plane *plane,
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

	/* No scaling: the window's DDA is programmed for 1:1.  */
	return drm_atomic_helper_check_plane_state(state, crtc_state,
	    DRM_PLANE_NO_SCALING, DRM_PLANE_NO_SCALING, false, true);
}

static void
tegra_primary_atomic_update(struct drm_plane *plane,
    struct drm_atomic_commit *commit)
{
	struct tegra_crtc *tegra_crtc = container_of(plane, struct tegra_crtc,
	    primary);
	struct drm_plane_state *state = plane->state;
	struct drm_framebuffer *fb = state->fb;
	const u_int w = drm_rect_width(&state->dst);
	const u_int h = drm_rect_height(&state->dst);

	/* The address at the source rectangle's top left.  */
	const uint64_t paddr = drm_fb_dma_get_gem_addr(fb, state, 0);

	/* Window A's registers.  */
	DC_WRITE(tegra_crtc, DC_CMD_DISPLAY_WINDOW_HEADER_REG,
	    DC_CMD_DISPLAY_WINDOW_HEADER_WINDOW_A_SELECT);

	DC_WRITE(tegra_crtc, DC_WINC_A_COLOR_DEPTH_REG,
	    __SHIFTIN(DC_WINC_A_COLOR_DEPTH_DEPTH_T_A8R8G8B8,
	    DC_WINC_A_COLOR_DEPTH_DEPTH));
	DC_WRITE(tegra_crtc, DC_WINC_A_BYTE_SWAP_REG,
	    __SHIFTIN(DC_WINC_A_BYTE_SWAP_SWAP_NOSWAP,
	    DC_WINC_A_BYTE_SWAP_SWAP));

	/* Initial DDA: unscaled */
	DC_WRITE(tegra_crtc, DC_WINC_A_H_INITIAL_DDA_REG, 0);
	DC_WRITE(tegra_crtc, DC_WINC_A_V_INITIAL_DDA_REG, 0);
	DC_WRITE(tegra_crtc, DC_WINC_A_DDA_INCREMENT_REG, 0x10001000);

	/* Window position, size, stride */
	DC_WRITE(tegra_crtc, DC_WINC_A_POSITION_REG,
	    __SHIFTIN(0, DC_WINC_A_POSITION_V) |
	    __SHIFTIN(0, DC_WINC_A_POSITION_H));
	DC_WRITE(tegra_crtc, DC_WINC_A_SIZE_REG,
	    __SHIFTIN(h, DC_WINC_A_SIZE_V) |
	    __SHIFTIN(w, DC_WINC_A_SIZE_H));
	DC_WRITE(tegra_crtc, DC_WINC_A_PRESCALED_SIZE_REG,
	    __SHIFTIN(h, DC_WINC_A_PRESCALED_SIZE_V) |
	    __SHIFTIN(w * fb->format->cpp[0], DC_WINC_A_PRESCALED_SIZE_H));
	DC_WRITE(tegra_crtc, DC_WINC_A_LINE_STRIDE_REG,
	    __SHIFTIN(fb->pitches[0], DC_WINC_A_LINE_STRIDE_LINE_STRIDE));

	/* Framebuffer start address; the offsets are in it already.  */
	DC_WRITE(tegra_crtc, DC_WINBUF_A_START_ADDR_HI_REG, (paddr >> 32) & 3);
	DC_WRITE(tegra_crtc, DC_WINBUF_A_START_ADDR_REG, paddr & 0xffffffff);
	DC_WRITE(tegra_crtc, DC_WINBUF_A_ADDR_H_OFFSET_REG, 0);
	DC_WRITE(tegra_crtc, DC_WINBUF_A_ADDR_V_OFFSET_REG, 0);

	DC_WRITE(tegra_crtc, DC_WINBUF_A_SURFACE_KIND_REG,
	    __SHIFTIN(DC_WINBUF_A_SURFACE_KIND_SURFACE_KIND_PITCH,
	    DC_WINBUF_A_SURFACE_KIND_SURFACE_KIND));

	DC_WRITE(tegra_crtc, DC_WINC_A_WIN_OPTIONS_REG,
	    DC_WINC_A_WIN_OPTIONS_WIN_ENABLE);

	tegra_dc_commit(tegra_crtc, DC_CMD_STATE_CONTROL_WIN_A_UPDATE,
	    DC_CMD_STATE_CONTROL_WIN_A_ACT_REQ);
}

static void
tegra_primary_atomic_disable(struct drm_plane *plane,
    struct drm_atomic_commit *commit)
{
	struct tegra_crtc *tegra_crtc = container_of(plane, struct tegra_crtc,
	    primary);

	DC_WRITE(tegra_crtc, DC_CMD_DISPLAY_WINDOW_HEADER_REG,
	    DC_CMD_DISPLAY_WINDOW_HEADER_WINDOW_A_SELECT);
	DC_SET_CLEAR(tegra_crtc, DC_WINC_A_WIN_OPTIONS_REG,
	    0, DC_WINC_A_WIN_OPTIONS_WIN_ENABLE);
	tegra_dc_commit(tegra_crtc, DC_CMD_STATE_CONTROL_WIN_A_UPDATE,
	    DC_CMD_STATE_CONTROL_WIN_A_ACT_REQ);
}

static const struct drm_plane_helper_funcs tegra_primary_helper_funcs = {
	.atomic_check = tegra_primary_atomic_check,
	.atomic_update = tegra_primary_atomic_update,
	.atomic_disable = tegra_primary_atomic_disable,
};

/*
 * Cursor plane.  The controller reads a square RGBA image of 32 to 256
 * pixels; DRM's cursors (and the legacy cursor ioctls) are ARGB, so the
 * image is converted into a buffer of the CRTC's.
 */

static const uint32_t tegra_cursor_formats[] = {
	DRM_FORMAT_ARGB8888,
};

static int
tegra_cursor_atomic_check(struct drm_plane *plane,
    struct drm_atomic_commit *commit)
{
	struct drm_plane_state *state =
	    drm_atomic_get_new_plane_state(commit, plane);
	struct drm_crtc_state *crtc_state;
	u_int w, h;
	int error;

	if (state->crtc == NULL)
		return 0;

	crtc_state = drm_atomic_get_new_crtc_state(commit, state->crtc);
	if (IS_ERR(crtc_state))
		return PTR_ERR(crtc_state);

	error = drm_atomic_helper_check_plane_state(state, crtc_state,
	    DRM_PLANE_NO_SCALING, DRM_PLANE_NO_SCALING, true, true);
	if (error || !state->visible)
		return error;

	w = state->crtc_w;
	h = state->crtc_h;
	if (w != h || (w != 32 && w != 64 && w != 128 && w != 256))
		return -EINVAL;
	if (state->src_x != 0 || state->src_y != 0)
		return -EINVAL;

	return 0;
}

static void
tegra_cursor_atomic_update(struct drm_plane *plane,
    struct drm_atomic_commit *commit)
{
	struct tegra_crtc *tegra_crtc = container_of(plane, struct tegra_crtc,
	    cursor);
	struct drm_plane_state *state = plane->state;
	struct drm_framebuffer *fb = state->fb;
	struct drm_gem_dma_object *obj = drm_fb_dma_get_gem_obj(fb, 0);
	const u_int size = state->crtc_w;
	uint32_t cfg, x, y;

	cfg = __SHIFTIN(DC_DISP_CURSOR_START_ADDR_CLIPPING_DISPLAY,
			DC_DISP_CURSOR_START_ADDR_CLIPPING);
	switch (size) {
	case 32:
		cfg |= __SHIFTIN(DC_DISP_CURSOR_START_ADDR_SIZE_32,
				 DC_DISP_CURSOR_START_ADDR_SIZE);
		break;
	case 64:
		cfg |= __SHIFTIN(DC_DISP_CURSOR_START_ADDR_SIZE_64,
				 DC_DISP_CURSOR_START_ADDR_SIZE);
		break;
	case 128:
		cfg |= __SHIFTIN(DC_DISP_CURSOR_START_ADDR_SIZE_128,
				 DC_DISP_CURSOR_START_ADDR_SIZE);
		break;
	case 256:
		cfg |= __SHIFTIN(DC_DISP_CURSOR_START_ADDR_SIZE_256,
				 DC_DISP_CURSOR_START_ADDR_SIZE);
		break;
	}

	/* Copy the image, ARGB to RGBA, row by row (the fb has a pitch).  */
	const uint8_t *src = (const uint8_t *)obj->vaddr + fb->offsets[0];
	uint32_t *dst = tegra_crtc->cursor_vaddr;
	for (y = 0; y < size; y++) {
		const uint32_t *row = (const uint32_t *)(src +
		    (size_t)y * fb->pitches[0]);
		for (x = 0; x < size; x++) {
			const uint32_t px = row[x];
			dst[y * size + x] = (px << 8) | (px >> 24);
		}
	}

	const uint64_t paddr = tegra_crtc->cursor_paddr;

	DC_WRITE(tegra_crtc, DC_DISP_CURSOR_START_ADDR_HI_REG,
	    (paddr >> 32) & 3);
	cfg |= __SHIFTIN((paddr >> 10) & 0x3fffff,
			 DC_DISP_CURSOR_START_ADDR_ADDRESS_LO);
	DC_WRITE(tegra_crtc, DC_DISP_CURSOR_START_ADDR_REG, cfg);

	cfg = DC_READ(tegra_crtc, DC_DISP_BLEND_CURSOR_CONTROL_REG);
	cfg &= ~DC_DISP_BLEND_CURSOR_CONTROL_DST_BLEND_FACTOR_SEL;
	cfg |= __SHIFTIN(2, DC_DISP_BLEND_CURSOR_CONTROL_DST_BLEND_FACTOR_SEL);
	cfg &= ~DC_DISP_BLEND_CURSOR_CONTROL_SRC_BLEND_FACTOR_SEL;
	cfg |= __SHIFTIN(1, DC_DISP_BLEND_CURSOR_CONTROL_SRC_BLEND_FACTOR_SEL);
	cfg &= ~DC_DISP_BLEND_CURSOR_CONTROL_ALPHA;
	cfg |= __SHIFTIN(255, DC_DISP_BLEND_CURSOR_CONTROL_ALPHA);
	cfg |= DC_DISP_BLEND_CURSOR_CONTROL_MODE_SEL;
	DC_WRITE(tegra_crtc, DC_DISP_BLEND_CURSOR_CONTROL_REG, cfg);

	/* Position: 14-bit two's complement, so it may start off screen.  */
	DC_WRITE(tegra_crtc, DC_DISP_CURSOR_POSITION_REG,
	    __SHIFTIN(state->crtc_x & 0x3fff, DC_DISP_CURSOR_POSITION_H) |
	    __SHIFTIN(state->crtc_y & 0x3fff, DC_DISP_CURSOR_POSITION_V));

	DC_SET_CLEAR(tegra_crtc, DC_DISP_DISP_WIN_OPTIONS_REG,
	    DC_DISP_DISP_WIN_OPTIONS_CURSOR_ENABLE, 0);

	tegra_dc_commit(tegra_crtc,
	    DC_CMD_STATE_CONTROL_CURSOR_UPDATE |
	    DC_CMD_STATE_CONTROL_GENERAL_UPDATE,
	    DC_CMD_STATE_CONTROL_CURSOR_ACT_REQ |
	    DC_CMD_STATE_CONTROL_GENERAL_ACT_REQ);
}

static void
tegra_cursor_atomic_disable(struct drm_plane *plane,
    struct drm_atomic_commit *commit)
{
	struct tegra_crtc *tegra_crtc = container_of(plane, struct tegra_crtc,
	    cursor);

	DC_SET_CLEAR(tegra_crtc, DC_DISP_DISP_WIN_OPTIONS_REG,
	    0, DC_DISP_DISP_WIN_OPTIONS_CURSOR_ENABLE);
	tegra_dc_commit(tegra_crtc, DC_CMD_STATE_CONTROL_GENERAL_UPDATE,
	    DC_CMD_STATE_CONTROL_GENERAL_ACT_REQ);
}

static const struct drm_plane_helper_funcs tegra_cursor_helper_funcs = {
	.atomic_check = tegra_cursor_atomic_check,
	.atomic_update = tegra_cursor_atomic_update,
	.atomic_disable = tegra_cursor_atomic_disable,
};

static const struct drm_plane_funcs tegra_plane_funcs = {
	.update_plane = drm_atomic_helper_update_plane,
	.disable_plane = drm_atomic_helper_disable_plane,
	.destroy = drm_plane_cleanup,
	.reset = drm_atomic_helper_plane_reset,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_plane_destroy_state,
};

/* CRTC: a display controller.  */

static int
tegra_crtc_atomic_check(struct drm_crtc *crtc,
    struct drm_atomic_commit *commit)
{
	struct drm_crtc_state *state = drm_atomic_get_new_crtc_state(commit,
	    crtc);
	const bool enabled = state->plane_mask & drm_plane_mask(crtc->primary);

	/* The controller cannot scan out without window A.  */
	if (enabled != state->enable)
		return -EINVAL;

	return drm_atomic_add_affected_planes(commit, crtc);
}

static void
tegra_crtc_mode_set_nofb(struct drm_crtc *crtc)
{
	struct tegra_crtc *tegra_crtc = to_tegra_crtc(crtc);
	const struct drm_display_mode *mode = &crtc->state->adjusted_mode;
	const u_int hspw = mode->crtc_hsync_end - mode->crtc_hsync_start;
	const u_int hbp = mode->crtc_htotal - mode->crtc_hsync_end;
	const u_int hfp = mode->crtc_hsync_start - mode->crtc_hdisplay;
	const u_int vspw = mode->crtc_vsync_end - mode->crtc_vsync_start;
	const u_int vbp = mode->crtc_vtotal - mode->crtc_vsync_end;
	const u_int vfp = mode->crtc_vsync_start - mode->crtc_vdisplay;

	/* Access control */
	DC_WRITE(tegra_crtc, DC_CMD_STATE_ACCESS_REG, 0);

	/* Timing and signal options */
	DC_WRITE(tegra_crtc, DC_DISP_DISP_TIMING_OPTIONS_REG,
	    __SHIFTIN(1, DC_DISP_DISP_TIMING_OPTIONS_VSYNC_POS));
	DC_WRITE(tegra_crtc, DC_DISP_DISP_COLOR_CONTROL_REG,
	    __SHIFTIN(DC_DISP_DISP_COLOR_CONTROL_BASE_COLOR_SIZE_888,
		      DC_DISP_DISP_COLOR_CONTROL_BASE_COLOR_SIZE));
	DC_WRITE(tegra_crtc, DC_DISP_DISP_SIGNAL_OPTIONS0_REG,
	    DC_DISP_DISP_SIGNAL_OPTIONS0_H_PULSE2_ENABLE);
	DC_WRITE(tegra_crtc, DC_DISP_H_PULSE2_CONTROL_REG,
	    __SHIFTIN(DC_DISP_H_PULSE2_CONTROL_V_QUAL_VACTIVE,
		      DC_DISP_H_PULSE2_CONTROL_V_QUAL) |
	    __SHIFTIN(DC_DISP_H_PULSE2_CONTROL_LAST_END_A,
		      DC_DISP_H_PULSE2_CONTROL_LAST));

	const u_int pulse_start = 1 + hspw + hbp - 10;
	DC_WRITE(tegra_crtc, DC_DISP_H_PULSE2_POSITION_A_REG,
	    __SHIFTIN(pulse_start, DC_DISP_H_PULSE2_POSITION_A_START) |
	    __SHIFTIN(pulse_start + 8, DC_DISP_H_PULSE2_POSITION_A_END));

	/* Pixel clock */
	const u_int parent_rate = clk_get_rate(tegra_crtc->clk_parent);
	const u_int div = (parent_rate * 2) / (mode->crtc_clock * 1000) - 2;
	DC_WRITE(tegra_crtc, DC_DISP_DISP_CLOCK_CONTROL_REG,
	    __SHIFTIN(0, DC_DISP_DISP_CLOCK_CONTROL_PIXEL_CLK_DIVIDER) |
	    __SHIFTIN(div, DC_DISP_DISP_CLOCK_CONTROL_SHIFT_CLK_DIVIDER));

	/* Mode timings */
	DC_WRITE(tegra_crtc, DC_DISP_REF_TO_SYNC_REG,
	    __SHIFTIN(1, DC_DISP_REF_TO_SYNC_V) |
	    __SHIFTIN(1, DC_DISP_REF_TO_SYNC_H));
	DC_WRITE(tegra_crtc, DC_DISP_SYNC_WIDTH_REG,
	    __SHIFTIN(vspw, DC_DISP_SYNC_WIDTH_V) |
	    __SHIFTIN(hspw, DC_DISP_SYNC_WIDTH_H));
	DC_WRITE(tegra_crtc, DC_DISP_BACK_PORCH_REG,
	    __SHIFTIN(vbp, DC_DISP_BACK_PORCH_V) |
	    __SHIFTIN(hbp, DC_DISP_BACK_PORCH_H));
	DC_WRITE(tegra_crtc, DC_DISP_FRONT_PORCH_REG,
	    __SHIFTIN(vfp, DC_DISP_FRONT_PORCH_V) |
	    __SHIFTIN(hfp, DC_DISP_FRONT_PORCH_H));
	DC_WRITE(tegra_crtc, DC_DISP_DISP_ACTIVE_REG,
	    __SHIFTIN(mode->crtc_vdisplay, DC_DISP_DISP_ACTIVE_V) |
	    __SHIFTIN(mode->crtc_hdisplay, DC_DISP_DISP_ACTIVE_H));
}

#define	TEGRA_DC_POWER_ALL						\
	(DC_CMD_DISPLAY_POWER_CONTROL_PM1_ENABLE |			\
	 DC_CMD_DISPLAY_POWER_CONTROL_PM0_ENABLE |			\
	 DC_CMD_DISPLAY_POWER_CONTROL_PW4_ENABLE |			\
	 DC_CMD_DISPLAY_POWER_CONTROL_PW3_ENABLE |			\
	 DC_CMD_DISPLAY_POWER_CONTROL_PW2_ENABLE |			\
	 DC_CMD_DISPLAY_POWER_CONTROL_PW1_ENABLE |			\
	 DC_CMD_DISPLAY_POWER_CONTROL_PW0_ENABLE)

static void
tegra_crtc_atomic_enable(struct drm_crtc *crtc,
    struct drm_atomic_commit *commit)
{
	struct tegra_crtc *tegra_crtc = to_tegra_crtc(crtc);

	/* Enable continuous display mode */
	DC_WRITE(tegra_crtc, DC_CMD_DISPLAY_COMMAND_REG,
	    __SHIFTIN(DC_CMD_DISPLAY_COMMAND_DISPLAY_CTRL_MODE_C_DISPLAY,
	    DC_CMD_DISPLAY_COMMAND_DISPLAY_CTRL_MODE));

	/* Enable power */
	DC_SET_CLEAR(tegra_crtc, DC_CMD_DISPLAY_POWER_CONTROL_REG,
	    TEGRA_DC_POWER_ALL, 0);

	tegra_dc_commit(tegra_crtc,
	    DC_CMD_STATE_CONTROL_GENERAL_UPDATE |
	    DC_CMD_STATE_CONTROL_WIN_A_UPDATE,
	    DC_CMD_STATE_CONTROL_GENERAL_ACT_REQ |
	    DC_CMD_STATE_CONTROL_WIN_A_ACT_REQ);

	drm_crtc_vblank_on(crtc);
}

static void
tegra_crtc_atomic_disable(struct drm_crtc *crtc,
    struct drm_atomic_commit *commit)
{
	struct tegra_crtc *tegra_crtc = to_tegra_crtc(crtc);

	drm_crtc_vblank_off(crtc);

	DC_SET_CLEAR(tegra_crtc, DC_DISP_DISP_WIN_OPTIONS_REG,
	    0, DC_DISP_DISP_WIN_OPTIONS_HDMI_ENABLE);
	DC_SET_CLEAR(tegra_crtc, DC_CMD_DISPLAY_POWER_CONTROL_REG,
	    0, TEGRA_DC_POWER_ALL);
	DC_WRITE(tegra_crtc, DC_CMD_DISPLAY_COMMAND_REG,
	    __SHIFTIN(DC_CMD_DISPLAY_COMMAND_DISPLAY_CTRL_MODE_STOP,
	    DC_CMD_DISPLAY_COMMAND_DISPLAY_CTRL_MODE));
	tegra_dc_commit(tegra_crtc, DC_CMD_STATE_CONTROL_GENERAL_UPDATE,
	    DC_CMD_STATE_CONTROL_GENERAL_ACT_REQ);

	/* With vblanks off, a pending event is sent now.  */
	if (crtc->state->event && !crtc->state->active) {
		spin_lock_irq(&crtc->dev->event_lock);
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
		spin_unlock_irq(&crtc->dev->event_lock);
		crtc->state->event = NULL;
	}
}

static void
tegra_crtc_atomic_flush(struct drm_crtc *crtc,
    struct drm_atomic_commit *commit)
{
	struct tegra_crtc *tegra_crtc = to_tegra_crtc(crtc);
	struct tegra_drm_softc *sc = tegra_crtc->sc;
	struct drm_pending_vblank_event *event = crtc->state->event;
	int ret;

	if (event == NULL)
		return;
	crtc->state->event = NULL;

	/*
	 * Send the event at the next vertical blank, when the registers
	 * just written take effect (tegra_crtc_intr).  The vblank
	 * reference is taken first: not under event_lock.
	 */
	ret = drm_crtc_vblank_get(crtc);
	spin_lock_irq(&crtc->dev->event_lock);
	if (ret != 0) {
		drm_crtc_send_vblank_event(crtc, event);
	} else {
		if (tegra_crtc->event != NULL)	/* XXX leaky; KASSERT? */
			aprint_error_dev(sc->sc_dev, "unfinished vblank\n");
		tegra_crtc->event = event;
	}
	spin_unlock_irq(&crtc->dev->event_lock);
}

static const struct drm_crtc_helper_funcs tegra_crtc_helper_funcs = {
	.atomic_check = tegra_crtc_atomic_check,
	.mode_set_nofb = tegra_crtc_mode_set_nofb,
	.atomic_enable = tegra_crtc_atomic_enable,
	.atomic_disable = tegra_crtc_atomic_disable,
	.atomic_flush = tegra_crtc_atomic_flush,
};

static u32
tegra_crtc_get_vblank_counter(struct drm_crtc *crtc)
{

	return atomic_load_relaxed(&to_tegra_crtc(crtc)->vbl_received);
}

static int
tegra_crtc_enable_vblank(struct drm_crtc *crtc)
{

	DC_SET_CLEAR(to_tegra_crtc(crtc), DC_CMD_INT_MASK_REG,
	    DC_CMD_INT_V_BLANK, 0);
	return 0;
}

static void
tegra_crtc_disable_vblank(struct drm_crtc *crtc)
{
	struct tegra_crtc *tegra_crtc = to_tegra_crtc(crtc);

	DC_SET_CLEAR(tegra_crtc, DC_CMD_INT_MASK_REG, 0, DC_CMD_INT_V_BLANK);
	DC_WRITE(tegra_crtc, DC_CMD_INT_STATUS_REG, DC_CMD_INT_V_BLANK);
}

static void
tegra_crtc_destroy(struct drm_crtc *crtc)
{
	struct tegra_crtc *tegra_crtc = to_tegra_crtc(crtc);
	struct tegra_drm_softc *sc = tegra_crtc->sc;

	drm_crtc_cleanup(crtc);
	if (tegra_crtc->ih)
		intr_disestablish(tegra_crtc->ih);
	if (tegra_crtc->cursor_vaddr)
		dma_free_wc(sc->sc_ldev,
		    TEGRA_CURSOR_MAX * TEGRA_CURSOR_MAX * 4,
		    tegra_crtc->cursor_vaddr, tegra_crtc->cursor_paddr);
	bus_space_unmap(tegra_crtc->bst, tegra_crtc->bsh, tegra_crtc->size);
}

static const struct drm_crtc_funcs tegra_crtc_funcs = {
	.set_config = drm_atomic_helper_set_config,
	.destroy = tegra_crtc_destroy,
	.page_flip = drm_atomic_helper_page_flip,
	.reset = drm_atomic_helper_crtc_reset,
	.atomic_duplicate_state = drm_atomic_helper_crtc_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_crtc_destroy_state,
	.get_vblank_counter = tegra_crtc_get_vblank_counter,
	.enable_vblank = tegra_crtc_enable_vblank,
	.disable_vblank = tegra_crtc_disable_vblank,
};

static int
tegra_crtc_intr(void *priv)
{
	struct tegra_crtc *tegra_crtc = priv;
	struct drm_crtc *crtc = &tegra_crtc->base;
	struct drm_device *ddev = crtc->dev;

	const uint32_t status = DC_READ(tegra_crtc, DC_CMD_INT_STATUS_REG);

	if ((status & DC_CMD_INT_V_BLANK) == 0)
		return 0;

	DC_WRITE(tegra_crtc, DC_CMD_INT_STATUS_REG, DC_CMD_INT_V_BLANK);
	atomic_inc_32(&tegra_crtc->vbl_received);
	drm_crtc_handle_vblank(crtc);

	spin_lock(&ddev->event_lock);
	if (tegra_crtc->event != NULL) {
		drm_crtc_send_vblank_event(crtc, tegra_crtc->event);
		tegra_crtc->event = NULL;
		drm_crtc_vblank_put(crtc);
	}
	spin_unlock(&ddev->event_lock);

	return 1;
}

static int
tegra_crtc_init(struct tegra_drm_softc *sc, int index)
{
	struct drm_device *ddev = sc->sc_ddev;
	struct tegra_crtc *crtc = &sc->sc_crtc[index];
	bus_addr_t offset;
	bus_size_t size;
	u_int intr;
	int error;

	if (sc->sc_clk_dc[index] == NULL ||
	    sc->sc_clk_hdmi_parent == NULL ||
	    sc->sc_rst_dc[index] == NULL) {
		aprint_error_dev(sc->sc_dev,
		    "no clocks configured for crtc %d\n", index);
		return -EIO;
	}

	switch (index) {
	case 0:
		offset = TEGRA_GHOST_BASE + TEGRA_DISPLAYA_OFFSET;
		size = TEGRA_DISPLAYA_SIZE;
		intr = TEGRA_INTR_DISPLAYA;
		break;
	case 1:
		offset = TEGRA_GHOST_BASE + TEGRA_DISPLAYB_OFFSET;
		size = TEGRA_DISPLAYB_SIZE;
		intr = TEGRA_INTR_DISPLAYB;
		break;
	default:
		return -EINVAL;
	}

	crtc->sc = sc;
	crtc->index = index;
	crtc->bst = sc->sc_bst;
	error = bus_space_map(crtc->bst, offset, size, 0, &crtc->bsh);
	if (error)
		return -error;
	crtc->size = size;

	crtc->cursor_vaddr = dma_alloc_wc(sc->sc_ldev,
	    TEGRA_CURSOR_MAX * TEGRA_CURSOR_MAX * 4, &crtc->cursor_paddr,
	    GFP_KERNEL);
	if (crtc->cursor_vaddr == NULL) {
		bus_space_unmap(crtc->bst, crtc->bsh, crtc->size);
		return -ENOMEM;
	}

	/* Enter reset */
	fdtbus_reset_assert(sc->sc_rst_dc[index]);

	/* Turn on power to display partition */
	const u_int pmc_partid = index == 0 ? PMC_PARTID_DIS : PMC_PARTID_DISB;
	tegra_pmc_power(pmc_partid, true);
	tegra_pmc_remove_clamping(pmc_partid);

	/* Set parent clock to the HDMI parent (ignoring DC parent in DT!) */
	error = clk_set_parent(sc->sc_clk_dc[index],
	    sc->sc_clk_hdmi_parent);
	if (error) {
		aprint_error_dev(sc->sc_dev,
		    "failed to set crtc %d clock parent: %d\n", index, error);
		return -error;
	}

	/* Enable DC clock */
	error = clk_enable(sc->sc_clk_dc[index]);
	if (error) {
		aprint_error_dev(sc->sc_dev,
		    "failed to enable crtc %d clock: %d\n", index, error);
		return -error;
	}

	/* Leave reset */
	fdtbus_reset_deassert(sc->sc_rst_dc[index]);

	crtc->clk_parent = sc->sc_clk_hdmi_parent;

	error = drm_universal_plane_init(ddev, &crtc->primary,
	    __BIT(index), &tegra_plane_funcs,
	    tegra_primary_formats, __arraycount(tegra_primary_formats),
	    tegra_modifiers, DRM_PLANE_TYPE_PRIMARY, NULL);
	if (error)
		return error;
	drm_plane_helper_add(&crtc->primary, &tegra_primary_helper_funcs);

	error = drm_universal_plane_init(ddev, &crtc->cursor,
	    __BIT(index), &tegra_plane_funcs,
	    tegra_cursor_formats, __arraycount(tegra_cursor_formats),
	    tegra_modifiers, DRM_PLANE_TYPE_CURSOR, NULL);
	if (error)
		return error;
	drm_plane_helper_add(&crtc->cursor, &tegra_cursor_helper_funcs);

	error = drm_crtc_init_with_planes(ddev, &crtc->base, &crtc->primary,
	    &crtc->cursor, &tegra_crtc_funcs, NULL);
	if (error)
		return error;
	drm_crtc_helper_add(&crtc->base, &tegra_crtc_helper_funcs);

	DC_WRITE(crtc, DC_CMD_INT_ENABLE_REG, DC_CMD_INT_V_BLANK);
	crtc->ih = intr_establish_xname(intr, IPL_VM, IST_LEVEL | IST_MPSAFE,
	    tegra_crtc_intr, crtc, device_xname(sc->sc_dev));
	if (crtc->ih == NULL) {
		aprint_error_dev(sc->sc_dev,
		    "failed to establish interrupt for crtc %d\n", index);
	}

	return 0;
}

/* Encoder: the HDMI transmitter (SOR).  */

static const struct drm_encoder_funcs tegra_encoder_funcs = {
	.destroy = drm_encoder_cleanup,
};

static int
tegra_encoder_hdmi_set_clock(struct drm_encoder *encoder, u_int rate)
{
	struct tegra_drm_softc * const sc = tegra_drm_private(encoder->dev);
	int error;

	/* Enter reset */
	fdtbus_reset_assert(sc->sc_rst_hdmi);

	/* Set HDMI parent clock */
	error = clk_set_parent(sc->sc_clk_hdmi, sc->sc_clk_hdmi_parent);
	if (error) {
		aprint_error_dev(sc->sc_dev, "couldn't set hdmi parent: %d\n",
		    error);
		return -error;
	}

	/* Set dot clock frequency */
	error = clk_set_rate(sc->sc_clk_hdmi, rate);
	if (error) {
		aprint_error_dev(sc->sc_dev, "couldn't set hdmi clock: %d\n",
		    error);
		return -error;
	}
	error = clk_enable(sc->sc_clk_hdmi);
	if (error) {
		aprint_error_dev(sc->sc_dev, "couldn't enable hdmi clock: %d\n",
		    error);
		return -error;
	}

	/* Leave reset */
	fdtbus_reset_deassert(sc->sc_rst_hdmi);

	return 0;
}

/*
 * Program the transmitter for the new mode, and route the controller
 * driving it to it.
 */
static void
tegra_encoder_atomic_mode_set(struct drm_encoder *encoder,
    struct drm_crtc_state *crtc_state, struct drm_connector_state *conn_state)
{
	struct tegra_drm_softc * const sc = tegra_drm_private(encoder->dev);
	struct tegra_encoder *tegra_encoder = to_tegra_encoder(encoder);
	struct tegra_crtc *tegra_crtc = to_tegra_crtc(crtc_state->crtc);
	struct drm_connector *connector = conn_state->connector;
	struct tegra_connector *tegra_connector =
	    to_tegra_connector(connector);
	const struct drm_display_mode *mode = &crtc_state->adjusted_mode;
	const struct tegra_hdmi_tmds_config *tmds = NULL;
	uint32_t input_ctrl;
	int retry;
	u_int i;

	tegra_encoder_hdmi_set_clock(encoder, mode->crtc_clock * 1000);

	for (i = 0; i < __arraycount(tegra_hdmi_tmds_config); i++) {
		if (tegra_hdmi_tmds_config[i].dot_clock >= mode->crtc_clock) {
			break;
		}
	}
	if (i < __arraycount(tegra_hdmi_tmds_config)) {
		tmds = &tegra_hdmi_tmds_config[i];
	} else {
		tmds = &tegra_hdmi_tmds_config[__arraycount(tegra_hdmi_tmds_config) - 1];
	}

	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_PLL0_REG, tmds->sor_pll0);
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_PLL1_REG, tmds->sor_pll1);
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_LANE_DRIVE_CURRENT_REG,
	    tmds->sor_lane_drive_current);
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_PE_CURRENT_REG,
	    tmds->pe_current);
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_IO_PEAK_CURRENT_REG,
	    tmds->sor_io_peak_current);
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_PAD_CTLS0_REG,
	    tmds->sor_pad_ctls0);

	const u_int div = (mode->crtc_clock / 1000) * 4;
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_REFCLK_REG,
	    __SHIFTIN(div >> 2, HDMI_NV_PDISP_SOR_REFCLK_DIV_INT) |
	    __SHIFTIN(div & 3, HDMI_NV_PDISP_SOR_REFCLK_DIV_FRAC));

	HDMI_SET_CLEAR(tegra_encoder, HDMI_NV_PDISP_SOR_CSTM_REG,
	    __SHIFTIN(HDMI_NV_PDISP_SOR_CSTM_MODE_TMDS,
		      HDMI_NV_PDISP_SOR_CSTM_MODE) |
	    __SHIFTIN(2, HDMI_NV_PDISP_SOR_CSTM_ROTCLK) |
	    HDMI_NV_PDISP_SOR_CSTM_PLLDIV,
	    HDMI_NV_PDISP_SOR_CSTM_MODE |
	    HDMI_NV_PDISP_SOR_CSTM_ROTCLK |
	    HDMI_NV_PDISP_SOR_CSTM_LVDS_EN);

	const uint32_t inst =
	    HDMI_NV_PDISP_SOR_SEQ_INST_DRIVE_PWM_OUT_LO |
	    HDMI_NV_PDISP_SOR_SEQ_INST_HALT |
	    __SHIFTIN(2, HDMI_NV_PDISP_SOR_SEQ_INST_WAIT_UNITS) |
	    __SHIFTIN(1, HDMI_NV_PDISP_SOR_SEQ_INST_WAIT_TIME);
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_SEQ_INST0_REG, inst);
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_SEQ_INST8_REG, inst);

	input_ctrl = __SHIFTIN(tegra_crtc->index,
			       HDMI_NV_PDISP_INPUT_CONTROL_HDMI_SRC_SELECT);
	if (mode->crtc_hdisplay != 640 || mode->crtc_vdisplay != 480)
		input_ctrl |= HDMI_NV_PDISP_INPUT_CONTROL_ARM_VIDEO_RANGE;
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_INPUT_CONTROL_REG, input_ctrl);

	/* Start SOR */
	HDMI_SET_CLEAR(tegra_encoder, HDMI_NV_PDISP_SOR_PLL0_REG,
	    0,
	    HDMI_NV_PDISP_SOR_PLL0_PWR |
	    HDMI_NV_PDISP_SOR_PLL0_VCOPD |
	    HDMI_NV_PDISP_SOR_PLL0_PULLDOWN);
	delay(10);
	HDMI_SET_CLEAR(tegra_encoder, HDMI_NV_PDISP_SOR_PLL0_REG,
	    0,
	    HDMI_NV_PDISP_SOR_PLL0_PDBG);

	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_PWR_REG,
	    HDMI_NV_PDISP_SOR_PWR_NORMAL_STATE |
	    HDMI_NV_PDISP_SOR_PWR_SETTING_NEW);

	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_PWR_REG,
	    HDMI_NV_PDISP_SOR_PWR_NORMAL_STATE);

	for (retry = 10000; retry > 0; retry--) {
		const uint32_t pwr = HDMI_READ(tegra_encoder,
		    HDMI_NV_PDISP_SOR_PWR_REG);
		if ((pwr & HDMI_NV_PDISP_SOR_PWR_SETTING_NEW) == 0)
			break;
		delay(10);
	}
	if (retry == 0) {
		aprint_error_dev(sc->sc_dev, "timeout enabling SOR power\n");
	}

	uint32_t state2 =
	    __SHIFTIN(1, HDMI_NV_PDISP_SOR_STATE2_ASY_OWNER) |
	    __SHIFTIN(3, HDMI_NV_PDISP_SOR_STATE2_ASY_SUBOWNER) |
	    __SHIFTIN(1, HDMI_NV_PDISP_SOR_STATE2_ASY_CRCMODE) |
	    __SHIFTIN(1, HDMI_NV_PDISP_SOR_STATE2_ASY_PROTOCOL);
	if (mode->flags & DRM_MODE_FLAG_NHSYNC)
		state2 |= HDMI_NV_PDISP_SOR_STATE2_ASY_HSYNCPOL;
	if (mode->flags & DRM_MODE_FLAG_NVSYNC)
		state2 |= HDMI_NV_PDISP_SOR_STATE2_ASY_VSYNCPOL;
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_STATE2_REG, state2);

	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_STATE1_REG,
	    __SHIFTIN(HDMI_NV_PDISP_SOR_STATE1_ASY_HEAD_OPMODE_AWAKE,
		      HDMI_NV_PDISP_SOR_STATE1_ASY_HEAD_OPMODE) |
	    HDMI_NV_PDISP_SOR_STATE1_ASY_ORMODE);

	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_STATE0_REG, 0);

	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_STATE0_REG,
	    HDMI_NV_PDISP_SOR_STATE0_UPDATE);

	HDMI_SET_CLEAR(tegra_encoder, HDMI_NV_PDISP_SOR_STATE1_REG,
	    HDMI_NV_PDISP_SOR_STATE1_ATTACHED, 0);

	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_STATE0_REG, 0);

	const u_int rekey = 56;
	const u_int hspw = mode->hsync_end - mode->hsync_start;
	const u_int hbp = mode->htotal - mode->hsync_end;
	const u_int hfp = mode->hsync_start - mode->hdisplay;
	const u_int max_ac_packet = (hspw + hbp + hfp - rekey - 18) / 32;
	uint32_t ctrl =
	    __SHIFTIN(rekey, HDMI_NV_PDISP_HDMI_CTRL_REKEY) |
	    __SHIFTIN(max_ac_packet, HDMI_NV_PDISP_HDMI_CTRL_MAX_AC_PACKET);
	if (tegra_connector && tegra_connector->has_hdmi_sink) {
		ctrl |= HDMI_NV_PDISP_HDMI_CTRL_ENABLE; /* HDMI ENABLE */
	}
	HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_HDMI_CTRL_REG, ctrl);

	if (tegra_connector && tegra_connector->has_hdmi_sink &&
	    tegra_connector->has_audio) {
		struct hdmi_audio_infoframe ai;
		struct hdmi_avi_infoframe avii;
		uint8_t aibuf[HDMI_INFOFRAME_HEADER_SIZE + HDMI_AUDIO_INFOFRAME_SIZE];
		uint8_t aviibuf[HDMI_INFOFRAME_HEADER_SIZE + HDMI_AVI_INFOFRAME_SIZE];
		const u_int n = 6144;	/* 48 kHz */
		const u_int cts = ((mode->crtc_clock * 10) * (n / 128)) / 480;

		HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_SOR_AUDIO_CNTRL0_REG,
		    __SHIFTIN(HDMI_NV_PDISP_SOR_AUDIO_CNTRL0_SOURCE_SELECT_AUTO,
			      HDMI_NV_PDISP_SOR_AUDIO_CNTRL0_SOURCE_SELECT) |
		    HDMI_NV_PDISP_SOR_AUDIO_CNTRL0_INJECT_NULLSMPL);
		HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_AUDIO_N_REG,
		    HDMI_NV_PDISP_AUDIO_N_RESETF |
		    HDMI_NV_PDISP_AUDIO_N_GENERATE |
		    __SHIFTIN(n - 1, HDMI_NV_PDISP_AUDIO_N_VALUE));

		HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_HDMI_SPARE_REG,
		    HDMI_NV_PDISP_HDMI_SPARE_HW_CTS |
		    HDMI_NV_PDISP_HDMI_SPARE_FORCE_SW_CTS |
		    __SHIFTIN(1, HDMI_NV_PDISP_HDMI_SPARE_CTS_RESET_VAL));

		/*
		 * When HW_CTS=1 and FORCE_SW_CTS=1, the CTS is programmed by
		 * software in the 44.1 kHz register regardless of chosen rate.
		 */
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_ACR_0441_SUBPACK_LOW_REG,
		    cts << 8);
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_ACR_0441_SUBPACK_HIGH_REG,
		    0x80000000 | n);

		HDMI_SET_CLEAR(tegra_encoder, HDMI_NV_PDISP_AUDIO_N_REG, 0,
		    HDMI_NV_PDISP_AUDIO_N_RESETF);

		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_SOR_AUDIO_AVAL_0480_REG, 24000);

		hdmi_audio_infoframe_init(&ai);
		ai.channels = 2;
		hdmi_audio_infoframe_pack(&ai, aibuf, sizeof(aibuf));
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AUDIO_INFOFRAME_HEADER_REG,
		    aibuf[0] | (aibuf[1] << 8) | (aibuf[2] << 16));
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AUDIO_INFOFRAME_SUBPACK0_LOW_REG,
		    aibuf[3] | (aibuf[4] << 8) |
		    (aibuf[5] << 16) | (aibuf[6] << 24));
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AUDIO_INFOFRAME_SUBPACK0_HIGH_REG,
		    aibuf[7] | (aibuf[8] << 8) | (aibuf[9] << 16));

		hdmi_avi_infoframe_init(&avii);
		drm_hdmi_avi_infoframe_from_display_mode(&avii, connector,
		    mode);
		hdmi_avi_infoframe_pack(&avii, aviibuf, sizeof(aviibuf));
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AVI_INFOFRAME_HEADER_REG,
		    aviibuf[0] | (aviibuf[1] << 8) | (aviibuf[2] << 16));
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AVI_INFOFRAME_SUBPACK0_LOW_REG,
		    aviibuf[3] | (aviibuf[4] << 8) |
		    (aviibuf[5] << 16) | (aviibuf[6] << 24));
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AVI_INFOFRAME_SUBPACK0_HIGH_REG,
		    aviibuf[7] | (aviibuf[8] << 8) | (aviibuf[9] << 16));
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AVI_INFOFRAME_SUBPACK1_LOW_REG,
		    aviibuf[10] | (aviibuf[11] << 8) |
		    (aviibuf[12] << 16) | (aviibuf[13] << 24));
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AVI_INFOFRAME_SUBPACK1_HIGH_REG,
		    aviibuf[14] | (aviibuf[15] << 8) | (aviibuf[16] << 16));

		HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_HDMI_GENERIC_CTRL_REG,
		    HDMI_NV_PDISP_HDMI_GENERIC_CTRL_AUDIO);
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AVI_INFOFRAME_CTRL_REG,
		    HDMI_NV_PDISP_HDMI_AVI_INFOFRAME_CTRL_ENABLE);
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AUDIO_INFOFRAME_CTRL_REG,
		    HDMI_NV_PDISP_HDMI_AUDIO_INFOFRAME_CTRL_ENABLE);
		HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_HDMI_ACR_CTRL_REG, 0);
	} else {
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_GENERIC_CTRL_REG, 0);
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AVI_INFOFRAME_CTRL_REG, 0);
		HDMI_WRITE(tegra_encoder,
		    HDMI_NV_PDISP_HDMI_AUDIO_INFOFRAME_CTRL_REG, 0);
		HDMI_WRITE(tegra_encoder, HDMI_NV_PDISP_HDMI_ACR_CTRL_REG, 0);
	}

	/* Enable DC output to HDMI */
	DC_SET_CLEAR(tegra_crtc, DC_DISP_DISP_WIN_OPTIONS_REG,
	    DC_DISP_DISP_WIN_OPTIONS_HDMI_ENABLE, 0);

	/* Commit settings */
	DC_WRITE(tegra_crtc, DC_CMD_STATE_CONTROL_REG,
	    DC_CMD_STATE_CONTROL_GENERAL_UPDATE |
	    DC_CMD_STATE_CONTROL_WIN_A_UPDATE);
	DC_WRITE(tegra_crtc, DC_CMD_STATE_CONTROL_REG,
	    DC_CMD_STATE_CONTROL_GENERAL_ACT_REQ |
	    DC_CMD_STATE_CONTROL_WIN_A_ACT_REQ);
}

static void
tegra_encoder_enable(struct drm_encoder *encoder)
{

	HDMI_SET_CLEAR(to_tegra_encoder(encoder), HDMI_NV_PDISP_SOR_BLANK_REG,
	    0, HDMI_NV_PDISP_SOR_BLANK_OVERRIDE);
}

static void
tegra_encoder_disable(struct drm_encoder *encoder)
{

	HDMI_SET_CLEAR(to_tegra_encoder(encoder), HDMI_NV_PDISP_SOR_BLANK_REG,
	    HDMI_NV_PDISP_SOR_BLANK_OVERRIDE, 0);
}

static const struct drm_encoder_helper_funcs tegra_encoder_helper_funcs = {
	.atomic_mode_set = tegra_encoder_atomic_mode_set,
	.enable = tegra_encoder_enable,
	.disable = tegra_encoder_disable,
};

static int
tegra_encoder_init(struct tegra_drm_softc *sc)
{
	struct drm_device *ddev = sc->sc_ddev;
	struct tegra_encoder *encoder = &sc->sc_encoder;
	int error;

	if (sc->sc_clk_hdmi == NULL ||
	    sc->sc_clk_hdmi_parent == NULL ||
	    sc->sc_rst_hdmi == NULL) {
		aprint_error_dev(sc->sc_dev, "no clocks configured for hdmi\n");
		return -EIO;
	}

	const bus_addr_t offset = TEGRA_GHOST_BASE + TEGRA_HDMI_OFFSET;
	const bus_size_t size = TEGRA_HDMI_SIZE;

	encoder->bst = sc->sc_bst;
	error = bus_space_map(encoder->bst, offset, size, 0, &encoder->bsh);
	if (error)
		return -error;
	encoder->size = size;

	tegra_pmc_hdmi_enable();

	/* Enable parent PLL */
	error = clk_set_rate(sc->sc_clk_hdmi_parent, 594000000);
	if (error) {
		aprint_error_dev(sc->sc_dev,
		    "couldn't set hdmi parent PLL rate: %d\n", error);
		return -error;
	}
	error = clk_enable(sc->sc_clk_hdmi_parent);
	if (error) {
		aprint_error_dev(sc->sc_dev,
		    "couldn't enable hdmi parent PLL: %d\n", error);
		return -error;
	}

	encoder->base.possible_crtcs = __BIT(0) | __BIT(1);
	error = drm_encoder_init(ddev, &encoder->base, &tegra_encoder_funcs,
	    DRM_MODE_ENCODER_TMDS, NULL);
	if (error)
		return error;
	drm_encoder_helper_add(&encoder->base, &tegra_encoder_helper_funcs);

	return 0;
}

/* Connector: HDMI, with hot-plug detection by GPIO and EDID by DDC.  */

static enum drm_connector_status
tegra_connector_detect(struct drm_connector *connector, bool force)
{
	struct tegra_connector *tegra_connector = to_tegra_connector(connector);

	if (!tegra_connector->hpd) {
		tegra_connector->has_hdmi_sink = false;
		tegra_connector->has_audio = false;
		return connector_status_connected;
	}

	if (fdtbus_gpio_read(tegra_connector->hpd))
		return connector_status_connected;

	/* For tegra_cec: no sink, no CEC physical address.  */
	prop_dictionary_remove(device_properties(tegra_connector->sc->sc_dev),
	    "physical-address");
	tegra_connector->has_hdmi_sink = false;
	tegra_connector->has_audio = false;
	return connector_status_disconnected;
}

static const struct drm_connector_funcs tegra_connector_funcs = {
	.detect = tegra_connector_detect,
	.fill_modes = drm_helper_probe_single_connector_modes,
	.destroy = drm_connector_cleanup,
	.reset = drm_atomic_helper_connector_reset,
	.atomic_duplicate_state = drm_atomic_helper_connector_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_connector_destroy_state,
};

static int
tegra_connector_get_modes(struct drm_connector *connector)
{
	struct tegra_connector *tegra_connector = to_tegra_connector(connector);
	struct tegra_drm_softc * const sc = tegra_connector->sc;
	prop_dictionary_t prop = device_properties(sc->sc_dev);
	char edid[EDID_LENGTH * 4];
	struct edid *pedid = NULL;
	int error, block;

	if (tegra_connector->ddc) {
		memset(edid, 0, sizeof(edid));
		for (block = 0; block < 4; block++) {
			error = ddc_read_edid_block(tegra_connector->ddc,
			    &edid[block * EDID_LENGTH], EDID_LENGTH, block);
			if (error)
				break;
			if (block == 0) {
				pedid = (struct edid *)edid;
				if (edid[0x7e] == 0)
					break;
			}
		}
	}

	if (pedid) {
		if (sc->sc_force_dvi) {
			tegra_connector->has_hdmi_sink = false;
			tegra_connector->has_audio = false;
		} else {
			tegra_connector->has_hdmi_sink =
			    drm_detect_hdmi_monitor(pedid);
			tegra_connector->has_audio =
			    drm_detect_monitor_audio(pedid);
		}
		drm_connector_update_edid_property(connector, pedid);
		error = drm_add_edid_modes(connector, pedid);
		if (drm_detect_hdmi_monitor(pedid)) {
			prop_dictionary_set_uint16(prop, "physical-address",
			    connector->display_info.source_physical_address);
		}
		return error;
	} else {
		drm_connector_update_edid_property(connector, NULL);
		return 0;
	}
}

static const struct drm_connector_helper_funcs tegra_connector_helper_funcs = {
	.get_modes = tegra_connector_get_modes,
};

static int
tegra_connector_init(struct tegra_drm_softc *sc)
{
	struct tegra_connector *connector = &sc->sc_connector;
	int error;

	connector->sc = sc;
	error = drm_connector_init(sc->sc_ddev, &connector->base,
	    &tegra_connector_funcs, DRM_MODE_CONNECTOR_HDMIA);
	if (error)
		return error;
	drm_connector_helper_add(&connector->base,
	    &tegra_connector_helper_funcs);

	connector->base.interlace_allowed = false;
	connector->base.doublescan_allowed = false;
	connector->base.polled =
	    DRM_CONNECTOR_POLL_CONNECT | DRM_CONNECTOR_POLL_DISCONNECT;

	connector->hpd = sc->sc_pin_hpd;
	if (!connector->hpd)
		aprint_error_dev(sc->sc_dev,
		    "failed to find hpd pin for connector\n");
	connector->ddc = sc->sc_ddc;
	if (!connector->ddc)
		aprint_error_dev(sc->sc_dev,
		    "failed to find ddc device for connector\n");

	return drm_connector_attach_encoder(&connector->base,
	    &sc->sc_encoder.base);
}

int
tegra_drm_mode_init(struct tegra_drm_softc *sc)
{
	struct drm_device *ddev = sc->sc_ddev;
	int error, i;

	error = drmm_mode_config_init(ddev);
	if (error)
		return error;
	ddev->mode_config.min_width = 0;
	ddev->mode_config.min_height = 0;
	ddev->mode_config.max_width = 4096;
	ddev->mode_config.max_height = 2160;
	ddev->mode_config.cursor_width = TEGRA_CURSOR_MAX;
	ddev->mode_config.cursor_height = TEGRA_CURSOR_MAX;
	ddev->mode_config.funcs = &tegra_mode_config_funcs;

	for (i = 0; i < TEGRA_DC_NCRTC; i++) {
		error = tegra_crtc_init(sc, i);
		if (error)
			return error;
	}

	error = tegra_encoder_init(sc);
	if (error)
		return error;

	error = tegra_connector_init(sc);
	if (error)
		return error;

	error = drm_vblank_init(ddev, TEGRA_DC_NCRTC);
	if (error)
		return error;

	drm_mode_config_reset(ddev);
	drm_kms_helper_poll_init(ddev);
	return 0;
}
