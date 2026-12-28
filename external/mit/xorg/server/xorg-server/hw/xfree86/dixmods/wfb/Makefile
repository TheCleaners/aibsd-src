#	$NetBSD: Makefile,v 1.3 2016/08/12 01:15:50 mrg Exp $

# fb that reaches pixmaps through functions of the driver.  The server has
# no use for it itself: a module for the drivers that ask for it.
XMODULEDIR=	${X11USRLIBDIR}/modules

.include "../../../../Makefile.serverlib"
.include "../../../../Makefile.servermod"

LIB=	wfb

.PATH:	${X11SRCDIR.xorg-server}/hw/xfree86/dixmods
SRCS=	${SRCS.fb} fbmodule.c

CPPFLAGS+=	-DFB_ACCESS_WRAPPER

.include "../../../../fb/Makefile.fb"
