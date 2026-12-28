#	$NetBSD$
#
# ROCm, on a machine with an AMD GPU; elsewhere the tests are skipped.

NOMAN=		# defined

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/rocm
BINDIR=		${TESTSDIR}

TESTS_SH=	t_rocm

PROGS=		h_opencl
PROGS_CXX=	h_hsa h_hiprtc
# Compiled by the test, with hipcc.
FILESDIR=	${TESTSDIR}
FILES=		h_hip.hip

CPPFLAGS+=	-idirafter ${DESTDIR}${X11INCDIR}
CPPFLAGS.h_hiprtc.cc+=	-D__HIP_PLATFORM_AMD__
CXXFLAGS+=	-Wno-error=old-style-cast -Wno-old-style-cast
LDADD.h_opencl=	-lOpenCL -lm
_ROCMLDADD=	-L${DESTDIR}${X11USRLIBDIR} -Wl,-rpath,${X11USRLIBDIR} \
		-Wl,-rpath-link,${DESTDIR}${X11USRLIBDIR}
LDADD.h_hsa=	${_ROCMLDADD} -lhsa-runtime64
LDADD.h_hiprtc=	${_ROCMLDADD} -lhiprtc -lamdhip64

.include <bsd.test.mk>
