NOMAN=		# defined

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/mesa

TESTS_C=	t_llvmpipe

# EGL and GLES from glvnd, with Mesa behind them.  The test links no
# libm of its own: the case it checks needs a program without it.
CPPFLAGS+=	-I${DESTDIR}${X11INCDIR}
LDADD+=		-L${DESTDIR}${X11USRLIBDIR} -Wl,-rpath,${X11USRLIBDIR}
LDADD+=		-lEGL -lGLESv2

.include <bsd.test.mk>
