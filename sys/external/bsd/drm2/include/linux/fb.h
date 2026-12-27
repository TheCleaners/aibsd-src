/*	$NetBSD: fb.h,v 1.7 2021/12/19 11:07:42 riastradh Exp $	*/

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

#ifndef _LINUX_FB_H_
#define _LINUX_FB_H_

#include <sys/ioccom.h>
#include <sys/systm.h>

#include <linux/kgdb.h>
#include <linux/notifier.h>
#include <linux/init.h>
#include <linux/err.h>
#include <linux/list.h>
#include <linux/slab.h>
#include <linux/types.h>

#define	PICOS2KHZ(PICOS)	(1000000000ul / (PICOS))
#define	KHZ2PICOS(KHZ)		(1000000000ul / (KHZ))

/*
 * fbdev, the framebuffer interface DRM's fbdev emulation fills in
 * (drm_fb_helper.c, drm_fbdev_*.c).  The structures carry the fields
 * that code uses, with Linux's names; layouts are aiBSD's (no user
 * space sees them).  On NetBSD the console is genfb/wsdisplay, which
 * draws into the framebuffer itself, so fbcon's drawing operations are
 * never called.  register_framebuffer attaches a drmfb device (a genfb,
 * so a wsdisplay with its screens) under the driver's device, and
 * unregister_framebuffer detaches it: see drm2/drm/drmfb.c.
 */

struct device;
struct fb_info;
struct module;
struct page;
struct vm_area_struct;

#define	FBINFO_STATE_RUNNING	0
#define	FBINFO_STATE_SUSPENDED	1

#define	FBINFO_VIRTFB		__BIT(2)	/* framebuffer in system RAM */
#define	FBINFO_READS_FAST	__BIT(3)
#define	FBINFO_HIDE_SMEM_START	__BIT(4)

#define	FB_TYPE_PACKED_PIXELS	0
#define	FB_VISUAL_TRUECOLOR	2
#define	FB_VISUAL_PSEUDOCOLOR	3
#define	FB_ACCEL_NONE		0

#define	FB_ACTIVATE_NOW		0
#define	FB_ACTIVATE_KD_TEXT	0x100

#define	FB_ROTATE_UR		0
#define	FB_ROTATE_CW		1
#define	FB_ROTATE_UD		2
#define	FB_ROTATE_CCW		3

#define	FB_BLANK_UNBLANK	0
#define	FB_BLANK_NORMAL		1
#define	FB_BLANK_VSYNC_SUSPEND	2
#define	FB_BLANK_HSYNC_SUSPEND	3
#define	FB_BLANK_POWERDOWN	4

#define	FBIO_WAITFORVSYNC	_IOW('F', 0x20, uint32_t)

struct fb_bitfield {
	uint32_t	offset;
	uint32_t	length;
	uint32_t	msb_right;
};

struct fb_var_screeninfo {
	uint32_t		xres, yres;
	uint32_t		xres_virtual, yres_virtual;
	uint32_t		xoffset, yoffset;
	uint32_t		bits_per_pixel;
	uint32_t		grayscale;
	struct fb_bitfield	red, green, blue, transp;
	uint32_t		nonstd;
	uint32_t		activate;
	uint32_t		height, width;		/* mm */
	uint32_t		accel_flags;
	uint32_t		pixclock;		/* ps */
	uint32_t		left_margin, right_margin;
	uint32_t		upper_margin, lower_margin;
	uint32_t		hsync_len, vsync_len;
	uint32_t		sync;
	uint32_t		vmode;
	uint32_t		rotate;
	uint32_t		colorspace;
	uint32_t		reserved[4];
};

struct fb_fix_screeninfo {
	char		id[16];
	unsigned long	smem_start;	/* physical */
	uint32_t	smem_len;
	uint32_t	type;
	uint32_t	type_aux;
	uint32_t	visual;
	uint16_t	xpanstep, ypanstep, ywrapstep;
	uint32_t	line_length;
	unsigned long	mmio_start;
	uint32_t	mmio_len;
	uint32_t	accel;
};

struct fb_cmap {
	uint32_t	start;
	uint32_t	len;
	uint16_t	*red, *green, *blue, *transp;
};

struct fb_fillrect;
struct fb_copyarea;
struct fb_image;

struct fb_ops {
	struct module	*owner;
	int	(*fb_open)(struct fb_info *, int);
	int	(*fb_release)(struct fb_info *, int);
	ssize_t	(*fb_read)(struct fb_info *, char __user *, size_t, loff_t *);
	ssize_t	(*fb_write)(struct fb_info *, const char __user *, size_t,
		    loff_t *);
	int	(*fb_check_var)(struct fb_var_screeninfo *, struct fb_info *);
	int	(*fb_set_par)(struct fb_info *);
	int	(*fb_setcmap)(struct fb_cmap *, struct fb_info *);
	int	(*fb_blank)(int, struct fb_info *);
	int	(*fb_pan_display)(struct fb_var_screeninfo *, struct fb_info *);
	void	(*fb_fillrect)(struct fb_info *, const struct fb_fillrect *);
	void	(*fb_copyarea)(struct fb_info *, const struct fb_copyarea *);
	void	(*fb_imageblit)(struct fb_info *, const struct fb_image *);
	int	(*fb_ioctl)(struct fb_info *, unsigned int, unsigned long);
	int	(*fb_mmap)(struct fb_info *, struct vm_area_struct *);
	void	(*fb_destroy)(struct fb_info *);
};

/* Deferred I/O: writes to a mapped shadow buffer flushed later.  */
struct fb_deferred_io_pageref {
	struct page		*page;
	unsigned long		offset;
	struct list_head	list;
};

struct fb_deferred_io {
	unsigned long	delay;		/* ticks */
	struct page	*(*get_page)(struct fb_info *, unsigned long);
	void		(*deferred_io)(struct fb_info *, struct list_head *);
};

struct fb_info {
	int				node;
	int				flags;
	int				fbcon_rotate_hint;
	struct fb_var_screeninfo	var;
	struct fb_fix_screeninfo	fix;
	struct fb_cmap			cmap;
	const struct fb_ops		*fbops;
	struct device			*device;
	struct fb_deferred_io		*fbdefio;
	union {
		char __iomem		*screen_base;
		char			*screen_buffer;
	};
	unsigned long			screen_size;
	void				*pseudo_palette;
	uint32_t			state;		/* FBINFO_STATE_* */
	bool				skip_vt_switch;
	bool				skip_panic;
	void				*par;		/* driver's */
	void				*nbsd_drmfb;	/* drmfb device_t */
	bool				nbsd_damaged;	/* drawn while suspended */
};

static inline int
fb_get_options(const char *name, char **options)
{
	return 0;
}

static inline struct fb_info *
framebuffer_alloc(size_t size, struct device *dev)
{
	struct fb_info *info;

	info = kzalloc(sizeof(*info) + size, GFP_KERNEL);
	if (info == NULL)
		return NULL;
	if (size)
		info->par = info + 1;
	info->device = dev;
	info->fbcon_rotate_hint = -1;
	return info;
}

static inline void
framebuffer_release(struct fb_info *info)
{

	kfree(info);
}

static inline int
fb_alloc_cmap(struct fb_cmap *cmap, int len, int transp)
{
	const size_t size = len * sizeof(uint16_t);

	memset(cmap, 0, sizeof(*cmap));
	if (len <= 0)
		return 0;
	cmap->red = kzalloc(size, GFP_KERNEL);
	cmap->green = kzalloc(size, GFP_KERNEL);
	cmap->blue = kzalloc(size, GFP_KERNEL);
	if (transp)
		cmap->transp = kzalloc(size, GFP_KERNEL);
	if (cmap->red == NULL || cmap->green == NULL || cmap->blue == NULL ||
	    (transp && cmap->transp == NULL)) {
		kfree(cmap->red); kfree(cmap->green);
		kfree(cmap->blue); kfree(cmap->transp);
		memset(cmap, 0, sizeof(*cmap));
		return -ENOMEM;
	}
	cmap->len = len;
	return 0;
}

static inline void
fb_dealloc_cmap(struct fb_cmap *cmap)
{

	kfree(cmap->red);
	kfree(cmap->green);
	kfree(cmap->blue);
	kfree(cmap->transp);
	memset(cmap, 0, sizeof(*cmap));
}

#define	register_framebuffer	linux_register_framebuffer
#define	unregister_framebuffer	linux_unregister_framebuffer

int	register_framebuffer(struct fb_info *);
void	unregister_framebuffer(struct fb_info *);

#define	fb_set_suspend		linux_fb_set_suspend
void	fb_set_suspend(struct fb_info *, int);

static inline int
fb_deferred_io_init(struct fb_info *info)
{
	(void)info;
	return 0;
}

static inline void
fb_deferred_io_cleanup(struct fb_info *info)
{
	(void)info;
}

static inline int
fb_deferred_io_mmap(struct fb_info *info, struct vm_area_struct *vma)
{
	(void)info; (void)vma;
	return -ENODEV;		/* no fbdev device nodes on NetBSD */
}

/*
 * fbcon's drawing and /dev/fb read/write operations, generated in
 * Linux; never called here (see above), so nothing is generated and
 * the operations stay NULL.  The damage they would report comes from
 * the console instead (drm_fb_netbsd.c: drm_fb_helper_damage_area).
 */
#define	FB_GEN_DEFAULT_DEFERRED_SYSMEM_OPS(prefix, range, area)	      \
	static const int __fb_gen_##prefix __unused = 0
#define	FB_GEN_DEFAULT_DEFERRED_DMAMEM_OPS(prefix, range, area)	      \
	static const int __fb_gen_##prefix __unused = 0
#define	FB_GEN_DEFAULT_DEFERRED_IOMEM_OPS(prefix, range, area)	      \
	static inline void __unused __fb_gen_##prefix(void) {}
#define	FB_DEFAULT_DEFERRED_OPS(prefix)					      \
	.fb_mmap = fb_deferred_io_mmap
#define	__FB_DEFAULT_DEFERRED_OPS_RDWR(prefix)				      \
	.fb_read = NULL,						      \
	.fb_write = NULL
#define	__FB_DEFAULT_DEFERRED_OPS_DRAW(prefix)				      \
	.fb_fillrect = NULL,						      \
	.fb_copyarea = NULL,						      \
	.fb_imageblit = NULL

/* The same for framebuffers in I/O memory (VRAM) and system memory.  */
#define	__FB_DEFAULT_IOMEM_OPS_RDWR					      \
	.fb_read = NULL,						      \
	.fb_write = NULL
#define	__FB_DEFAULT_IOMEM_OPS_DRAW					      \
	.fb_fillrect = NULL,						      \
	.fb_copyarea = NULL,						      \
	.fb_imageblit = NULL
#define	__FB_DEFAULT_IOMEM_OPS_MMAP					      \
	.fb_mmap = NULL
#define	FB_DEFAULT_IOMEM_OPS						      \
	__FB_DEFAULT_IOMEM_OPS_RDWR,					      \
	__FB_DEFAULT_IOMEM_OPS_DRAW,					      \
	__FB_DEFAULT_IOMEM_OPS_MMAP
#define	__FB_DEFAULT_DMAMEM_OPS_RDWR	__FB_DEFAULT_IOMEM_OPS_RDWR
#define	__FB_DEFAULT_DMAMEM_OPS_DRAW	__FB_DEFAULT_IOMEM_OPS_DRAW
#define	__FB_DEFAULT_SYSMEM_OPS_RDWR	__FB_DEFAULT_IOMEM_OPS_RDWR
#define	__FB_DEFAULT_SYSMEM_OPS_DRAW	__FB_DEFAULT_IOMEM_OPS_DRAW
#define	FB_DEFAULT_SYSMEM_OPS						      \
	__FB_DEFAULT_SYSMEM_OPS_RDWR,					      \
	__FB_DEFAULT_SYSMEM_OPS_DRAW,					      \
	__FB_DEFAULT_IOMEM_OPS_MMAP

#define	fb_WARN_ON_ONCE(info, cond)	((void)(info), WARN_ON_ONCE(cond))

#endif  /* _LINUX_FB_H_ */
