# $NetBSD: Makefile,v 1.9 2025/01/23 12:32:38 christos Exp $

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/libexecinfo

TESTS_C+=	t_backtrace
TESTS_C+=	t_sig_backtrace
TESTS_C+=	t_backtrace_sandbox
TESTS_C+=	t_stub_backtrace
STRIPFLAG=

LDADD+=		-lexecinfo -lelf
DPADD+=		${LIBEXECINFO} ${LIBELF}

COPTS.t_backtrace.c=	-Wno-stack-protector
# Bind at load time: lazy binding would step through ld.elf_so.
LDFLAGS.t_stub_backtrace=	-Wl,-z,now
# Every function under test keeps its frame: no tail calls.
COPTS.t_stub_backtrace.c=	-fno-optimize-sibling-calls

# XXX temporary hack
.if ${MACHINE_CPU} == "arm"
COPTS.t_sig_backtrace.c=-fno-omit-frame-pointer
CPPFLAGS.t_sig_backtrace.c=-DNOINLINE_HACK
.endif

.include <bsd.test.mk>
