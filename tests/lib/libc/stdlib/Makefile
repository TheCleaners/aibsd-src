# $NetBSD: Makefile,v 1.36 2025/09/18 03:36:01 mrg Exp $

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/libc/stdlib

TESTS_C+=	t_a64l
TESTS_C+=	t_abort
TESTS_C+=	t_abs
TESTS_C+=	t_alloca
TESTS_C+=	t_atoi
TESTS_C+=	t_div
TESTS_C+=	t_getenv
TESTS_C+=	t_getenv_thread
TESTS_C+=	t_exit
TESTS_C+=	t_free_sized
TESTS_C+=	t_free_sized_replaced
TESTS_C+=	t_free_sized_static
TESTS_C+=	t_free_sized_replaced_static
TESTS_C+=	t_hsearch
TESTS_C+=	t_mktemp
TESTS_C+=	t_memalignment
TESTS_C+=	t_mi_vector_hash
TESTS_C+=	t_posix_memalign
TESTS_C+=	t_random
TESTS_C+=	t_realloc
TESTS_C+=	t_secure_getenv
TESTS_C+=	t_strfrom
TESTS_C+=	t_strtod
TESTS_C+=	t_strtol
TESTS_C+=	t_strtol_c23
TESTS_C+=	t_call_once
TESTS_C+=	t_call_once_static
TESTS_C+=	t_call_once_mt
TESTS_C+=	t_strtoi
TESTS_C+=	t_system

TESTS_SH+=	t_atexit
TESTS_SH+=	t_getopt
TESTS_SH+=	t_sort

MKMAN=no

BINDIR=		${TESTSDIR}

PROGS+=		h_atexit
PROGS+=		h_getopt h_getopt_long
PROGS+=		h_sort

# A strict language mode, where alloca is not the built-in by name.
COPTS.t_alloca.c+=	-std=c11

CFLAGS.t_memalignment.c+=	-fno-builtin
CFLAGS.t_posix_memalign.c+=	-fno-builtin-posix_memalign
CFLAGS.t_posix_memalign.c+=	-fno-builtin-aligned_alloc

CPPFLAGS.t_strtod.c+=  -D__TEST_FENV
LDADD.t_strtod=			-lm
DPADD.t_strtod+=		${LIBM}

LDADD.t_getenv_thread=	-lpthread
LDADD.t_abort+=	-lpthread
LDADD.t_mktemp+=	-Wl,--no-fatal-warnings

COPTS.h_getopt_long.c+=	${CC_WNO_CALLOC_TRANSPOSED_ARGS}

COPTS.t_strtol_c23.c+=	-std=gnu23
COPTS.t_call_once.c+=	-std=gnu23
SRCS.t_call_once_static=	t_call_once.c
LDSTATIC.t_call_once_static=	-static
LDADD.t_call_once_mt+=	-lpthread
DPADD.t_call_once_mt+=	${LIBPTHREAD}

# the same tests linked statically: a static program with its own
# allocator must link, and its free must still get the blocks
SRCS.t_free_sized_static=		t_free_sized.c
LDSTATIC.t_free_sized_static=		-static
SRCS.t_free_sized_replaced_static=	t_free_sized_replaced.c
LDSTATIC.t_free_sized_replaced_static=	-static

.include <bsd.test.mk>
