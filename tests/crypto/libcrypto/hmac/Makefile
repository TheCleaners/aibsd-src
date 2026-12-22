# $NetBSD: Makefile,v 1.1 2009/02/13 20:58:15 jmmv Exp $

HELPER_NAME=	hmactest
HELPER_DIR=	hmac

# A key of 16 bytes, not a string.
COPTS.hmactest.c+=	${${ACTIVE_CC} == "gcc":? -Wno-error=unterminated-string-initialization :}

.include <bsd.init.mk>
