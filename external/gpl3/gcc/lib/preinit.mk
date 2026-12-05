# $NetBSD: preinit.mk,v 1.3 2025/03/23 23:58:56 christos Exp $

FILE=lib${LIB}_preinit.o
FILES+=${FILE}
FILESDIR=${LIBDIR}
FILESBUILD+=${FILE}
CLEANFILES+=${FILE} ${LIB}_preinit.o

.if defined(PREINIT_NOASLR)
# The sanitizers that need ASLR off carry, in the object GCC links into
# every program that uses them, a PaX note that asks for it (see
# pax_noaslr.S); the kernel combines it with crt's.
.PATH.S: ${NETBSDSRCDIR}/external/bsd/compiler_rt
CLEANFILES+=pax_noaslr.o
${FILE}: ${LIB}_preinit.o pax_noaslr.o
	${_MKTARGET_CREATE}
	${LD} -r -o ${.TARGET} ${.ALLSRC}
.else
${FILE}: ${LIB}_preinit.o
	${_MKTARGET_CREATE}
	cp ${.ALLSRC} ${.TARGET}
.endif

.include <bsd.files.mk>
