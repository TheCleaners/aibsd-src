# $NetBSD: Makefile,v 1.16 2026/09/18 22:32:24 nia Exp $

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/libc/string
DBG=-g

COPTS.t_strcat.c+= ${CC_WNO_STRINGOP_TRUNCATION}

TESTS_C+=	t_bm
TESTS_C+=	t_memchr
TESTS_C+=	t_memcpy
TESTS_C+=	t_memmem
TESTS_C+=	t_memset
TESTS_C+=	t_popcount
TESTS_C+=	t_strcasecmp_l
TESTS_C+=	t_strcat
TESTS_C+=	t_strchr
TESTS_C+=	t_strchrnul
TESTS_C+=	t_strcmp
TESTS_C+=	t_strcoll
TESTS_C+=	t_strcpy
TESTS_C+=	t_strcspn
TESTS_C+=	t_strerror
TESTS_C+=	t_stresep
TESTS_C+=	t_strlen
TESTS_C+=	t_string_random
TESTS_C+=	t_strpbrk
TESTS_C+=	t_strrchr
TESTS_C+=	t_strspn
TESTS_C+=	t_swab
TESTS_C+=	t_wcpcpy
TESTS_C+=	t_const_generic

WARNS=		4

# Explicitly tries to test this case
COPTS.t_memchr.c+=	${CC_WNO_STRINGOP_OVERREAD}
COPTS.t_strlen.c+=	${CC_WNO_STRINGOP_OVERREAD}
COPTS.t_string_random.c+=	${CC_WNO_STRINGOP_OVERREAD}

LDADD.t_string_random+=	-lpthread
DPADD.t_string_random+=	${LIBPTHREAD}

COPTS.t_const_generic.c+=	-std=gnu23

.include <bsd.test.mk>
