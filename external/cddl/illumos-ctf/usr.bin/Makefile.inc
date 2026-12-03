#	$NetBSD$

.ifndef _ILLUMOS_CTF_USR_BIN_MAKEFILE_INC_
_ILLUMOS_CTF_USR_BIN_MAKEFILE_INC_=1

.include "${.PARSEDIR}/../Makefile.ctf"

BINDIR?=	/usr/bin
CPPFLAGS+=	${ILLUMOS_CTF_INCLUDE}
.PATH:		${ILLUMOS_CTF_DIST}/cmd/${PROG}

.ifndef HOSTPROG
PROGDPLIBS+=	ctf	${ILLUMOS_CTF}/lib/libctf \
		dwarf	${NETBSDSRCDIR}/external/bsd/elftoolchain/lib/libdwarf \
		elf	${NETBSDSRCDIR}/external/bsd/elftoolchain/lib/libelf
LDADD+=		-lz -lpthread
DPADD+=		${LIBZ} ${LIBPTHREAD}
.endif

.endif
