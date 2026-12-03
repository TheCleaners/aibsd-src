#	$NetBSD$
#
# Private for now: libdtrace still uses external/cddl/osnet/lib/libctf.

LIBISPRIVATE=	yes
LIB=		ctf

.include <bsd.init.mk>
.include "../../Makefile.ctf"

SRCS=		${ILLUMOS_CTF_SRCS} ${LIBBPF_SRCS}
.PATH:		${ILLUMOS_CTF_LIBPATH}

.include <bsd.lib.mk>
