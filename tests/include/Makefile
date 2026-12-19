# $NetBSD: Makefile,v 1.11 2025/04/01 00:33:55 riastradh Exp $

NOMAN=		# defined

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/include
TESTS_SUBDIRS=	machine sys

TESTS_C=	t_ansi_source
TESTS_C+=	t_bitstring
TESTS_C+=	t_c23_ansi
TESTS_C+=	t_c23_float
TESTS_C+=	t_utmpx_layout
TESTS_C+=	t_c23_keywords
TESTS_C+=	t_c23_widths
TESTS_C+=	t_c23_widths_ns
TESTS_C+=	t_errno
TESTS_C+=	t_glob
TESTS_C+=	t_inttypes
TESTS_C+=	t_limits
TESTS_C+=	t_names
TESTS_C+=	t_netdb
TESTS_C+=	t_paths
TESTS_C+=	t_posix2024_hidden
TESTS_C+=	t_posix2024_visible
TESTS_C+=	t_stdckdint
TESTS_C+=	t_stddef
TESTS_C+=	t_stdint
TESTS_C+=	t_stdint_freestanding
TESTS_C+=	t_xopen800_visible

FILESDIR=	${TESTSDIR}
FILES=		d_bitstring_27.out
FILES+=		d_bitstring_32.out
FILES+=		d_bitstring_49.out
FILES+=		d_bitstring_64.out
FILES+=		d_bitstring_67.out
FILES+=		d_bitstring_8.out

CWARNFLAGS.clang+=	-Wno-uninitialized

# Strict C17 with only POSIX visible (see the test).
COPTS.t_c23_widths_ns.c+=	-std=c17 -D_POSIX_C_SOURCE=200809L
COPTS.t_c23_keywords.c+=	-std=c2x
# Strict ISO C: only ISO C names, all of them for the version.
COPTS.t_ansi_source.c+=		-std=c17 -D_ANSI_SOURCE
COPTS.t_c23_ansi.c+=		-std=c23 -D_ANSI_SOURCE
COPTS.t_c23_float.c+=		-std=c23
SRCS.t_utmpx_layout=	t_utmpx_layout.c h_utmpx_strict.c
COPTS.h_utmpx_strict.c+=	-std=c17 -D_XOPEN_SOURCE=800
# Strict C17 with only POSIX.1-2024 (or its XSI option) visible.
COPTS.t_posix2024_hidden.c+=	-std=c17 -D_POSIX_C_SOURCE=202405L
COPTS.t_posix2024_visible.c+=	-std=c17 -D_POSIX_C_SOURCE=202405L
COPTS.t_xopen800_visible.c+=	-std=c17 -D_XOPEN_SOURCE=800
COPTS.t_stdint_freestanding.c+=	-ffreestanding

# Generated name checks for every header, per strict mode (names/).
.include "${.CURDIR}/names/names.mk"
.PATH:		${.CURDIR}/names
SRCS.t_names=	t_names.c ${NAMES_POSIX2024} ${NAMES_XOPEN800} ${NAMES_C23}
COPTS.t_names.c+=		-std=c23

.include <bsd.test.mk>
