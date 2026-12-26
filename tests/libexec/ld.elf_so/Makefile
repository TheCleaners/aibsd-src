# $NetBSD: Makefile,v 1.36 2026/07/16 02:50:11 riastradh Exp $
#

NOMAN=		# defined

.include <bsd.own.mk>

.if ${MKPIC} != "no"

SUBDIR+=	helper_args
SUBDIR+=	helper_atexit_dso
SUBDIR+=	helper_cycle_a
SUBDIR+=	helper_dso1
SUBDIR+=	helper_dso3
SUBDIR+=	helper_fini_order
SUBDIR+=	helper_fork_dso
SUBDIR+=	helper_recurdso
SUBDIR+=	.WAIT
SUBDIR+=	helper_cycle_b
SUBDIR+=	helper_dso2
SUBDIR+=	helper_recurdso2
SUBDIR+=	.WAIT
SUBDIR+=	helper_cycle_user
SUBDIR+=	helper_ifunc_dso
SUBDIR+=	helper_next_strong
SUBDIR+=	helper_next_weak
SUBDIR+=	helper_order_a
SUBDIR+=	helper_order_c
SUBDIR+=	helper_textrel
SUBDIR+=	helper_symver_dso0
SUBDIR+=	.WAIT
SUBDIR+=	helper_order_b
SUBDIR+=	helper_symver_dso1
SUBDIR+=	.WAIT
SUBDIR+=	helper_symver_dso2
SUBDIR+=	.WAIT
SUBDIR+=	data

SUBDIR+=	helper_def_dynamic
SUBDIR+=	helper_def_static
SUBDIR+=	helper_onlydef
SUBDIR+=	.WAIT
SUBDIR+=	helper_abuse_dynamic
SUBDIR+=	helper_abuse_static
SUBDIR+=	helper_onlyctor_dynamic
SUBDIR+=	helper_onlyuse_dynamic
SUBDIR+=	helper_onlyuse_static
SUBDIR+=	helper_use_dynamic
SUBDIR+=	helper_use_static

TESTSDIR=	${TESTSBASE}/libexec/ld.elf_so

TESTS_C+=	t_cycle
TESTS_C+=	t_cycle_startup
TESTS_C+=	t_dladdr
TESTS_C+=	t_dlclose_atexit
TESTS_C+=	t_dlclose_thread
TESTS_C+=	t_dlerror-cleared
TESTS_C+=	t_dlerror-false
TESTS_C+=	t_dlinfo
TESTS_C+=	t_dlopen_x11
TESTS_C+=	t_dlsym_canonical
TESTS_C+=	t_dlsym_canonical_nopie
TESTS_C+=	t_dlsym_next
TESTS_C+=	t_dlvsym
TESTS_C+=	t_fini_order
TESTS_C+=	t_fork_init
TESTS_C+=	t_hash
TESTS_C+=	t_ifunc
TESTS_C+=	t_ifunc_norelro
TESTS_C+=	t_ifunc_norelro_now
TESTS_C+=	t_ifunc_now
TESTS_C+=	t_lazy_args
TESTS_C+=	t_rtld_r_debug
TESTS_C+=	t_rtld_r_debug_nopie
TESTS_C+=	t_textrel
TESTS_C+=	t_tls_extern
TESTS_C+=	t_tls_alignment

LDFLAGS.t_dladdr+=		-Wl,-export-dynamic

# Only in a program that isn't position-independent does a function of a
# library have its address in the program.
COPTS.t_dlsym_canonical_nopie.c+=	-fno-pie
LDADD.t_dlsym_canonical_nopie+=	-no-pie

SRCS.t_ifunc_now=		t_ifunc.c
SRCS.t_ifunc_norelro=		t_ifunc.c
SRCS.t_ifunc_norelro_now=	t_ifunc.c

# Programs written for other systems link with -ldl.
LDADD.t_dlinfo+=		-ldl

LDADD.t_dlclose_atexit+=	-Wl,-rpath,${TESTSDIR}

LDADD.t_dlclose_thread+=	-lpthread
LDADD.t_dlclose_thread+=	-Wl,-rpath,${TESTSDIR}
LDADD.t_dlclose_thread+=	-Wl,--export-dynamic

LDADD.t_ifunc+=			${${MKRELRO} != "no":?-Wl,-z,relro:}
LDADD.t_ifunc_now+=		${${MKRELRO} != "no":?-Wl,-z,relro:} -Wl,-z,now
LDADD.t_ifunc_norelro+=		${${MKRELRO} != "no":?-Wl,-z,norelro:}
LDADD.t_ifunc_norelro_now+=	${${MKRELRO} != "no":?-Wl,-z,norelro:} -Wl,-z,now

SRCS.t_rtld_r_debug_nopie=	t_rtld_r_debug.c

# If the port doesn't support PIE anyway, well, no big deal, we have
# two copies of the same tiny test.
LDADD.t_rtld_r_debug_nopie+=	-Wl,-no-pie

.PATH:	${NETBSDSRCDIR}/libexec/ld.elf_so
SRCS.t_hash+=	t_hash.c
SRCS.t_hash+=	hash.c
CPPFLAGS.t_hash.c+=	-I${NETBSDSRCDIR}/libexec/ld.elf_so

COPTS.t_rtld_r_debug.c += ${CC_WNO_MAYBE_UNINITIALIZED}

LDADD.t_dlerror-false=	-Wl,-rpath,/var/nonexistent/lib
# The library with the weak definitions must be loaded first.
NEXTWDIR!=		cd ${.CURDIR}/helper_next_weak && ${PRINTOBJDIR}
NEXTSDIR!=		cd ${.CURDIR}/helper_next_strong && ${PRINTOBJDIR}
LDADD.t_dlsym_next=	-Wl,-rpath,${TESTSDIR} \
			-L${NEXTWDIR} -lh_helper_next_weak \
			-L${NEXTSDIR} -lh_helper_next_strong
# The same test, with the libraries that need each other there from the
# start.
SRCS.t_cycle_startup=	t_cycle_startup.c
BUILDSYMLINKS+=		t_cycle.c t_cycle_startup.c
CPPFLAGS.t_cycle_startup.c+=	-DSTARTUP
CYCLEADIR!=		cd ${.CURDIR}/helper_cycle_a && ${PRINTOBJDIR}
CYCLEBDIR!=		cd ${.CURDIR}/helper_cycle_b && ${PRINTOBJDIR}
LDADD.t_cycle=		-Wl,-rpath,${TESTSDIR}
LDADD.t_cycle_startup=	-Wl,-rpath,${TESTSDIR} \
			-L${CYCLEADIR} -lh_helper_cycle_a \
			-L${CYCLEBDIR} -Wl,-rpath-link,${CYCLEBDIR}
LDADD.t_fini_order=	-Wl,-rpath,${TESTSDIR} -Wl,--export-dynamic
LDADD.t_fork_init=	-Wl,-rpath,${TESTSDIR}
# The dynamic linker writes to the code, too: PaX MPROTECT refuses that.
PAXCTL_FLAGS.t_textrel=	+m
LDADD.t_textrel=	-Wl,-rpath,${TESTSDIR}
LDADD.t_dlvsym=		-Wl,-rpath,${TESTSDIR}/h_helper_symver_dso2
.for t in t_ifunc t_ifunc_now t_ifunc_norelro t_ifunc_norelro_now
LDADD.${t}+=		-Wl,-rpath,${TESTSDIR} -lutil
DPADD.${t}+=		${LIBUTIL}
.endfor
ARGSDIR!=		cd ${.CURDIR}/helper_args && ${PRINTOBJDIR}
LDADD.t_lazy_args=	-Wl,-z,lazy -Wl,-rpath,${TESTSDIR} \
			-L${ARGSDIR} -lh_helper_args
LDADD.t_tls_extern+=	-Wl,-rpath,${TESTSDIR}

TESTS_SH+=		t_df_1_noopen
TESTS_SH+=		t_dl_symver
TESTS_SH+=		t_r_rel
TESTS_SH+=		t_thread_local_dtor

BINDIR=			${TESTSDIR}
PROGS+=			h_df_1_noopen1
SRCS.h_df_1_noopen1=	h_df_1_noopen.c

PROGS+=			h_df_1_noopen2
SRCS.h_df_1_noopen2=	h_df_1_noopen.c
LDADD.h_df_1_noopen2=	-lpthread

PROGS+=			h_thread_local_dtor
LDADD.h_thread_local_dtor=	-Wl,-rpath,${TESTSDIR}  -lpthread

PROGS+=			h_ifunc
SRCS.h_ifunc=		h_ifunc.c
IFUNCDIR!=		cd ${.CURDIR}/helper_ifunc_dso && ${PRINTOBJDIR}
LDADD.h_ifunc=		-Wl,-rpath,${TESTSDIR} -L${IFUNCDIR} -lh_helper_ifunc_dso
PROGS+=			h_ifunc_now
SRCS.h_ifunc_now=	h_ifunc.c
LDADD.h_ifunc_now=	${LDADD.h_ifunc} -Wl,-z,now

PROGS+=			h_locking
SRCS.h_locking=		h_locking.c
LDADD.h_locking=	-lpthread -Wl,--export-dynamic -Wl,-rpath,${TESTSDIR}

PROGS+=			h_dl_symver_v0
SRCS.h_dl_symver_v0=	h_dl_symver.c
V0ODIR!=		cd ${.CURDIR}/helper_symver_dso0 && ${PRINTOBJDIR}
LDADD.h_dl_symver_v0=	-L${V0ODIR} -lh_helper_symver_dso

PROGS+=			h_dl_symver_v1
SRCS.h_dl_symver_v1=	h_dl_symver.c
V1ODIR!=		cd ${.CURDIR}/helper_symver_dso1 && ${PRINTOBJDIR}
LDADD.h_dl_symver_v1=	-L${V1ODIR} -lh_helper_symver_dso

PROGS+=			h_dl_symver_v2
SRCS.h_dl_symver_v2=	h_dl_symver.c
V2ODIR!=		cd ${.CURDIR}/helper_symver_dso2 && ${PRINTOBJDIR}
LDADD.h_dl_symver_v2=	-L${V2ODIR} -lh_helper_symver_dso

PROGS+=			h_r_rel_pack
PROGS+=			h_r_rel_nopack

SRCS.h_r_rel_pack=	h_r_rel.c
SRCS.h_r_rel_nopack=	h_r_rel.c

COPTS.h_r_rel.c+=	-fpie
LDFLAGS.h_r_rel_pack=	-pie ${LD_PACK_RELATIVE_RELOCS}
LDFLAGS.h_r_rel_nopack=	-pie ${LD_NOPACK_RELATIVE_RELOCS}

.include <bsd.test.mk>

.else

NOPROG=	# defined
.include <bsd.prog.mk>

.endif
