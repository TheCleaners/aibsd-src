# $NetBSD: Makefile,v 1.16 2021/07/08 12:30:20 christos Exp $

NOMAN=
.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/libc/stdio

BINDIR=         ${TESTSDIR}

TESTS_C+=	t_clearerr
TESTS_C+=	t_fflush
TESTS_C+=	t_fmemopen
TESTS_C+=	t_fopen
TESTS_C+=	t_open_memstream
TESTS_C+=	t_fputc
TESTS_C+=	t_funopen
TESTS_C+=	t_popen
TESTS_C+=	t_printf
TESTS_C+=	t_printf_c23
TESTS_C+=	t_scanf
TESTS_C+=	t_scanf_c23
TESTS_C+=	t_unlocked

TESTS_SH+=	t_intr

COPTS.t_printf.c += -Wno-format-nonliteral
COPTS.t_printf_c23.c += -std=gnu23
COPTS.t_scanf_c23.c += -std=gnu23

PROGS+=		h_intr h_makenumbers h_testnumbers

LDADD.t_fflush+=	-lpthread
LDADD.t_scanf+=		-lpthread
DPADD.t_scanf+=		${LIBPTHREAD}
LDADD.t_unlocked+=	-lpthread
DPADD.t_unlocked+=	${LIBPTHREAD}

.include <bsd.test.mk>
