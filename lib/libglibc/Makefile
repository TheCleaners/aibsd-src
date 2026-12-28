#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
# What stands in for glibc, for Linux libraries in programs of ours; see
# glibc(7).  It is one shared object under the names of all of glibc's, in
# a directory that only ld.elf_so looks into: <bsd.lib.mk> makes libraries
# to link with, so this is built as a program, as ld.elf_so is.

NOSANITIZER=	# defined
NOLIBCSANITIZER=# defined
WARNS?=		5

PIE_CFLAGS=
PIE_LDFLAGS=
.include <bsd.own.mk>

PROG=		libc.so.6
BINDIR=		/usr/lib/glibc
MAN=		glibc.7

SRCS=		dl.c errno.c file.c locale.c misc.c proc.c pthread.c \
		signal.c socket.c stdio.c time.c same.S

# The tables of Linux's error and signal numbers are the kernel's.
.PATH:		${NETBSDSRCDIR}/sys/compat/linux/common
SRCS+=		linux_errno.c linux_signo.c

CPPFLAGS+=	-I${.CURDIR} -I${NETBSDSRCDIR}/sys -D_NETBSD_SOURCE \
		-D__LIBPTHREAD_SOURCE__	# the functions' own names
CFLAGS+=	-fPIC -fno-builtin
CWARNFLAGS+=	-Wno-missing-prototypes -Wno-missing-declarations \
		-Wno-format-nonliteral

same.S: same.list same.awk
	${_MKTARGET_CREATE}
	${TOOL_AWK} -f ${.CURDIR}/same.awk ${.CURDIR}/same.list \
	    > ${.TARGET}.tmp && mv -f ${.TARGET}.tmp ${.TARGET}
CLEANFILES+=	same.S same.S.tmp

# Not libgcc_s: what this is linked with is hidden from Linux libraries, and
# they use that one.
LDFLAGS+=	${${ACTIVE_CC} == "gcc":? -static-libgcc :}
LDFLAGS+=	-shared -Wl,-soname,${PROG} -Wl,-z,nodelete \
		-Wl,--no-undefined -Wl,--version-script=${.CURDIR}/glibc.map
LDADD+=		-lpthread -lrt -lm
DPADD+=		${LIBPTHREAD} ${LIBRT} ${LIBM} ${.CURDIR}/glibc.map

.if ${MKDEBUG} != "no"
${PROG}.link:
.else
${PROG}:
.endif
	${_MKTARGET_LINK}
	${CC} ${LDFLAGS} -o ${.TARGET} ${OBJS} ${LDADD}

.for l in ld-linux-x86-64.so.2 libdl.so.2 libm.so.6 libpthread.so.0 \
    librt.so.1 libutil.so.1
SYMLINKS+=	${PROG} ${BINDIR}/${l}
.endfor

# These libraries of ours have the interface that they have on Linux, some
# by another name; without X11 the links lead nowhere.
.for l in EGL.so.1 GL.so.1 X11-xcb.so.1 gbm.so.1 xcb-dri3.so.0 \
    xcb-glx.so.0 xcb-present.so.0 xcb-randr.so.0 xcb-sync.so.1 \
    xcb-xfixes.so.0
SYMLINKS+=	${X11USRLIBDIR}/lib${l} ${BINDIR}/lib${l}
.endfor
SYMLINKS+=	${X11USRLIBDIR}/libX11.so.7 ${BINDIR}/libX11.so.6
SYMLINKS+=	${X11USRLIBDIR}/libXext.so.7 ${BINDIR}/libXext.so.6
SYMLINKS+=	${X11USRLIBDIR}/libdrm.so.3 ${BINDIR}/libdrm.so.2
SYMLINKS+=	${X11USRLIBDIR}/libxcb.so.2 ${BINDIR}/libxcb.so.1

.include <bsd.prog.mk>
