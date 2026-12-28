#	$NetBSD$

.include <bsd.own.mk>

.PATH:		${.CURDIR}/dist/CL

# Without those for Windows' interfaces (cl_d3d10.h, cl_d3d11.h,
# cl_dx9_media_sharing.h and Intel's).
INCSDIR=	/usr/include/CL
INCS=		cl.h cl_egl.h cl_ext.h cl_ext_intel.h cl_function_types.h \
		cl_gl.h cl_gl_ext.h cl_half.h cl_icd.h cl_layer.h \
		cl_platform.h cl_va_api_media_sharing_intel.h cl_version.h \
		opencl.h

.include <bsd.prog.mk>
