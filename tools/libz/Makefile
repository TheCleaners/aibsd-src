#	$NetBSD$
#
# zlib for the host tools (LLVM's compressed sections), from the tree's
# zlib: the sources lib/libz builds.

HOSTLIB=	z

.include <bsd.hostinit.mk>

ZLIBDIR=	${NETBSDSRCDIR}/common/dist/zlib
.PATH:		${ZLIBDIR}

SRCS=	adler32.c compress.c crc32.c deflate.c infback.c inffast.c \
	inflate.c inftrees.c trees.c uncompr.c zutil.c gzwrite.c \
	gzlib.c gzread.c gzclose.c

HOST_CPPFLAGS+=	-I${ZLIBDIR} -DZLIB_CONST

.include <bsd.hostlib.mk>
