#	$NetBSD$

PROG=	ctfconvert

.include <bsd.init.mk>

# illumos installs the page with its build tools, as section 1ONBLD.
MAN=		ctfconvert.1
CLEANFILES+=	ctfconvert.1
ctfconvert.1: ${ILLUMOS_CTF_DIST}/tools/scripts/ctfconvert.1onbld
	${TOOL_SED} -e 's/^\.Dt ctfconvert 1ONBLD/.Dt CTFCONVERT 1/' \
	    ${.ALLSRC} > ${.TARGET}

.include <bsd.prog.mk>
