#	$NetBSD: Makefile,v 1.3 2024/10/30 19:56:34 christos Exp $

.include <bsd.own.mk>

DIST=${.CURDIR}/../dist
.PATH:  ${DIST}/programs

BINDIR=/usr/bin
PROG=zstd
SRCS= \
benchfn.c  \
benchzstd.c  \
datagen.c  \
dibio.c  \
fileio.c  \
fileio_asyncio.c  \
lorem.c  \
timefn.c  \
util.c  \
zstdcli.c  \
zstdcli_trace.c 

CFLAGS+=-pthread
LDFLAGS+=-pthread

# The program uses the library's internals (its thread pool, POOL_*),
# which the shared library does not export: like upstream's, it links
# the library's archive.
ZSTDOBJDIR!=	cd ${.CURDIR}/../lib && ${PRINTOBJDIR}
LDADD+=	${ZSTDOBJDIR}/libzstd.a
DPADD+=	${ZSTDOBJDIR}/libzstd.a
SYMLINKS+=      ${BINDIR}/zstd ${BINDIR}/zstdcat
SYMLINKS+=      ${BINDIR}/zstd ${BINDIR}/zstdmt
SYMLINKS+=      ${BINDIR}/zstd ${BINDIR}/unzstd

SCRIPTSDIR=	/usr/bin
SCRIPTS=	zstdgrep zstdless

MAN+=	zstd.1 zstdgrep.1 zstdless.1
MLINKS+=  zstd.1 zstdmt.1 zstd.1 zstdcat.1 zstd.1 unzstd.1

.include <bsd.prog.mk>
