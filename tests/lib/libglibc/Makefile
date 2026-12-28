#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/libglibc

TESTS_C=	t_glibc
# As in any program that loads such a library.
LDADD.t_glibc=	-lpthread
DPADD.t_glibc=	${LIBPTHREAD}

# Shared libraries as they come from Linux: with references to versions of
# glibc's symbols, and none to our libraries.
FILESDIR=	${TESTSDIR}
GLIBC.linux=	${DESTDIR}/usr/lib/glibc/libc.so.6
GLIBC.missing=	h_stub.so
# Our libraries that libc.so.6 needs have many warnings.
LINKLINUX=	${CC} ${CPPFLAGS:M--sysroot=*} -shared -nostdlib \
		-Wl,--no-warnings
.for l in linux missing
FILES+=		libh_${l}.so
CLEANFILES+=	libh_${l}.so h_${l}.o
h_${l}.o: h_${l}.c h_linux.h
	${_MKTARGET_COMPILE}
	${CC} ${CFLAGS} ${CPPFLAGS} -fPIC -fno-builtin -fno-stack-protector \
	    -Wno-missing-prototypes -c -o ${.TARGET} ${.CURDIR}/h_${l}.c
libh_${l}.so: h_${l}.o ${GLIBC.${l}}
	${_MKTARGET_LINK}
	${LINKLINUX} -Wl,-soname,${.TARGET} -o ${.TARGET} h_${l}.o ${GLIBC.${l}}
.endfor

CLEANFILES+=	h_stub.so
h_stub.so: h_stub.c h_stub.map
	${_MKTARGET_LINK}
	${LINKLINUX} -fPIC -Wl,-soname,libc.so.6 \
	    -Wl,--version-script=${.CURDIR}/h_stub.map \
	    -o ${.TARGET} ${.CURDIR}/h_stub.c

realall: ${FILES}

.include <bsd.test.mk>
