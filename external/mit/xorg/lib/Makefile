#	$NetBSD: Makefile,v 1.62 2025/09/19 22:08:30 mrg Exp $

# build libraries for xorg

.include <bsd.own.mk>

.include "mesa-which.mk"

SUBDIR=	libfontenc freetype libFS libICE
.if empty(MESA_GEN)
SUBDIR+=libglapi${OLD_SUFFIX}
.endif
SUBDIR+=libXau libXdmcp libdrm libpciaccess \
	libxcvt libxshmfence .WAIT
.if ${MACHINE_ARCH} == "i386" || ${MACHINE_ARCH} == "x86_64"
SUBDIR+=libdrm_intel
.endif
.if ${MACHINE_ARCH} == "i386" || ${MACHINE_ARCH} == "x86_64" || ${MACHINE} == "evbarm"
SUBDIR+=libdrm_amdgpu libdrm_nouveau
.endif
# AMD's system management library, and with it amd-smi(1).
.if ${MACHINE_ARCH} == "x86_64" && !defined(MLIBDIR)
SUBDIR+=../../amdsmi/lib/libamd_smi
.endif
SUBDIR+=libdrm_radeon pixman
.if !defined(MLIBDIR)
SUBDIR+=xkeyboard-config
.endif
SUBDIR+=libxcb \
	.WAIT \
	libX11 \
	.WAIT
.if !defined(MLIBDIR)
.if empty(MESA_GEN)
SUBDIR+=dri${OLD_SUFFIX} gallium${OLD_SUFFIX}
.endif
.endif
SUBDIR+=fontconfig libSM \
	.WAIT \
	libXcomposite libXdamage libXext libXfixes libXt \
	libxkbfile libepoxy \
	.WAIT
.if ${MACHINE_ARCH} == "i386" || ${MACHINE_ARCH} == "x86_64" || ${MACHINE} == "evbarm"
# libvdpau depends upon libX11 and libXext
SUBDIR+=libvdpau \
	.WAIT
.endif
SUBDIR+=libXi libXxf86vm \
	.WAIT
# libGL depends upon libXxf86vm
.if empty(MESA_GEN)
SUBDIR+=libGL${OLD_SUFFIX}
.else
# libGL, libEGL and the GLES libraries from libglvnd.  Mesa, a vendor
# behind them, follows below.
SUBDIR+=${GLVND_GEN}
.endif
SUBDIR+=libXScrnSaver libXfont libXfont2 \
	libXinerama libXmu libXmuu libXpm libXrender \
	libXres libXtst libXvMC libXvMCW libXv libXxf86dga \
	libxkbui \
	.WAIT
.if ${MACHINE_ARCH} == "i386" || ${MACHINE_ARCH} == "x86_64"
SUBDIR+=libI810XvMC
SUBDIR+=libIntelXvMC
SUBDIR+=libchromeXvMC
SUBDIR+=libchromeXvMCPro
.endif
SUBDIR+=libGLU libGLw libXaw6 libXaw libXcursor \
	libXrandr \
	.WAIT \
	libXpresent libXft \
	.WAIT \
	libXdmGreet \
	xcb-util
.if empty(MESA_GEN)
SUBDIR+=libgbm${OLD_SUFFIX}
.if ${HAVE_XORG_EGL} != "no"
# libEGL depends upon libgbm
SUBDIR+=.WAIT libEGL${OLD_SUFFIX}
.endif
.endif

.if !empty(MESA_GEN)
# Mesa, built against libglvnd's headers: libGLX_mesa, libEGL_mesa,
# libgbm and the drivers in libgallium, and where it is generated its
# Vulkan driver and layers, which link libXrandr and xcb-util's
# libraries.  libva (its GLX display links libGL) loads the VA drivers,
# which are libgallium.  Before it, what only its OpenCL driver links.
.if ${MKRUST} != "no" && exists(${.PARSEDIR}/${MESA_GEN}/libRusticlOpenCL)
SUBDIR+=spirv-tools spirv-llvm-translator
.endif
SUBDIR+=.WAIT ${MESA_GEN} ${LIBVA_GEN}
# For postinstall(8): an /etc/drirc from before Mesa 26.
SUBDIR+=mesa/drirc-upgrade
# Vulkan: the headers (installed with the other headers) and the
# loader, libvulkan, which applications link; it opens Mesa's driver
# and layers by their manifests.
SUBDIR+=${VULKAN_GEN}
.endif

# ROCm, computing on AMD GPUs: on libdrm_amdgpu, with OpenGL's headers.
# clr links comgr and ROCr as installed.
.if ${MKROCM} != "no" && !defined(MLIBDIR)
SUBDIR+=.WAIT rocm/device-libs .WAIT rocm/comgr rocm/rocr .WAIT rocm/clr
.endif

.include <bsd.buildinstall.mk>
.include <bsd.subdir.mk>
