#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# vc4drm: Linux's vc4 driver (dist/drm/vc4, GPL only), the display
# pipeline of the Raspberry Pi's VideoCore (HVS, pixel valves, HDMI,
# composite, DSI, DPI); see sys/external/bsd/drm2/vc4.

KMOD=	vc4drm
IOCONF=	vc4drm.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3


.PATH:	${S}/external/bsd/drm2/vc4
.PATH:	${S}/external/bsd/drm2/dist/drm/vc4

SRCS+=	vc4_netbsd.c
SRCS+=	vc4_rpi_firmware.c

# GPL only: the module is built with MKDRM_GPL.
VC4_SRCS=	vc4_bo.c vc4_crtc.c vc4_dpi.c vc4_drv.c \
		vc4_fence.c vc4_gem.c vc4_hdmi.c vc4_hdmi_phy.c vc4_hvs.c \
		vc4_irq.c vc4_kms.c vc4_perfmon.c vc4_plane.c \
		vc4_render_cl.c vc4_txp.c vc4_v3d.c vc4_validate.c \
		vc4_validate_shaders.c vc4_vec.c
SRCS+=	${VC4_SRCS}
.for f in ${VC4_SRCS}
COPTS.${f}+=	${DRM_LINUX_CWARNFLAGS}
.endfor

.include <bsd.kmodule.mk>
