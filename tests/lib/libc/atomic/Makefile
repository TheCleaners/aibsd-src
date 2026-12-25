# $NetBSD: Makefile,v 1.2 2019/02/26 10:01:41 isaki Exp $

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/libc/atomic

TESTS_C+=	t_atomic_add
TESTS_C+=	t_atomic_and
TESTS_C+=	t_atomic_cas
TESTS_C+=	t_atomic_dec
TESTS_C+=	t_atomic_inc
TESTS_C+=	t_atomic_or
TESTS_C+=	t_atomic_swap
TESTS_C+=	t_stdatomic_functions

TESTS_C+=	t___sync_add
TESTS_C+=	t___sync_sub
TESTS_C+=	t___sync_or
TESTS_C+=	t___sync_and
TESTS_C+=	t___sync_xor
TESTS_C+=	t___sync_nand
TESTS_C+=	t___sync_compare_and_swap
TESTS_C+=	t___sync_lock
TESTS_C+=	t___atomic_8
TESTS_C+=	t___atomic_16
# -latomic: there is one, for programs that ask for it.
LDADD.t___atomic_16+=	-lpthread -latomic
DPADD.t___atomic_16+=	${LIBPTHREAD}
TESTS_C+=	t___atomic_generic
LDADD.t___atomic_generic+=	-lpthread
DPADD.t___atomic_generic+=	${LIBPTHREAD}

# libc's 64-bit compare-and-swap for the 486, linked statically: it is
# hidden in libc.
.if ${MACHINE_ARCH} == "i386"
TESTS_C+=	t_atomic64_up
LDSTATIC.t_atomic64_up=	-static
.endif

# The code conforms to new NAND semantics.  So this warning is not
# necessary here.
.if "${ACTIVE_CC}" == "gcc"
CPPFLAGS.t___sync_nand.c+=	-Wno-sync-nand
.elif "${ACTIVE_CC}" == "clang"
CPPFLAGS.t___sync_nand.c+=	-Wno-sync-fetch-and-nand-semantics-changed
.endif

MKMAN=no

BINDIR=		${TESTSDIR}

.include <bsd.test.mk>
