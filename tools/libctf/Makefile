#	$NetBSD$
#
# illumos's CTF library for the host tools; see
# external/cddl/illumos-ctf/Makefile.ctf.

HOSTLIB=	ctf

.include <bsd.hostinit.mk>
.include "${NETBSDSRCDIR}/external/cddl/illumos-ctf/Makefile.ctf"

SRCS=		${ILLUMOS_CTF_SRCS} ${LIBBPF_SRCS}
.PATH:		${ILLUMOS_CTF_LIBPATH}

ELFTOOLCHAIN_DIR=	${NETBSDSRCDIR}/external/bsd/elftoolchain/dist

.ifndef NOCOMPATLIB
COMPATLIB_NO_LIB= yes # only the include files, not the library
.-include	"${TOOLDIR}/share/compat/defs.mk"
.endif

CPPFLAGS+=	-I${.CURDIR}/../compat \
		-I${ELFTOOLCHAIN_DIR}/libelf \
		-I${ELFTOOLCHAIN_DIR}/libdwarf \
		-I${ELFTOOLCHAIN_DIR}/common \
		-I${TOOLDIR}/include

BUILD_OSTYPE!=  uname -s
.if ${BUILD_OSTYPE} == "Darwin"
CPPFLAGS+=	-no-cpp-precomp
.endif

CPPFLAGS+=	-DHAVE_NBTOOL_CONFIG_H=1 -D_FILE_OFFSET_BITS=64

HOST_CPPFLAGS:=	${CPPFLAGS} ${HOST_CPPFLAGS}
CPPFLAGS:=	# empty

.include <bsd.hostlib.mk>
