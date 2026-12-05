#	$NetBSD$

# What postinstall(8) needs to keep only the local settings in an
# /etc/drirc from before Mesa 26: migrate.awk, and the data mkdata.py
# makes from xsrc at import time (shipped-defaults.conf, gone).

.include <bsd.own.mk>

FILESDIR=	${X11ROOTDIR}/share/mesa/drirc-upgrade
FILES=		gone migrate.awk shipped-defaults.conf

.include <bsd.files.mk>
