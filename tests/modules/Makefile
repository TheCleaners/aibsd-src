# $NetBSD: Makefile,v 1.19 2020/04/26 09:08:40 maxv Exp $

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/modules

# Each test loads, unloads or depends on kernel modules: one at a time.
TEST_METADATA+=	is_exclusive=true

CPPFLAGS+=	-D_KERNTYPES

# Ideally this test could be in the parent Makefile, which could not descend
# into this directory at all.  Unfortunately, the etc/mtree/NetBSD.dist file
# creates the 'modules' subdirectory unconditionally, which if left empty
# will confuse atf-run.  Therefore we must install, at the very least, the
# Atffile into it.
TESTS_C=	t_modctl
TESTS_C+=	t_builtin
TESTS_C+=	t_kcov
TESTS_C+=	t_ufetchstore
TESTS_C+=	t_kmem
TESTS_C+=	t_pmap
TESTS_C+=	t_reclaim
TESTS_C+=	t_contig
TESTS_C+=	t_ipi
TESTS_C+=	t_callout
TESTS_C+=	t_bpf_write
TESTS_C+=	t_copy_nofault
TESTS_C+=	t_linkset
TESTS_C+=	t_pszdefer
TESTS_C+=	t_modmap
TESTS_C+=	t_uncached
TESTS_C+=	t_uvm_pin
TESTS_C+=	t_uvm_mirror
LDADD.t_uvm_mirror=	-lpthread -lrt
DPADD.t_uvm_mirror=	${LIBPTHREAD} ${LIBRT}
LDADD.t_uvm_pin=	-lpthread -lrt
DPADD.t_uvm_pin=	${LIBPTHREAD} ${LIBRT}
CPPFLAGS.t_ufetchstore.c+=-I${.CURDIR}/ufetchstore
.for i in t_modctl t_builtin t_kcov
LDADD.${i}=	-lprop
LDADD.${i}+=	-lrumpfs_kernfs ${LIBRUMPBASE}
.endfor

.if ${MACHINE} == "amd64"
TESTS_C+=	t_x86_pte
TESTS_C+=	t_cacheattr
TESTS_C+=	t_linux_mm
TESTS_C+=	t_linux_ioctl
TESTS_C+=	t_linux_acpi
TESTS_C+=	t_timecounter
.endif

TESTS_SH=	t_abi_uvm
TESTS_SH+=	t_affinity
TESTS_SH+=	t_compat_load
TESTS_SH+=	t_dev_detach
TESTS_SH+=	t_disk_detach
TESTS_SH+=	t_kmem_load
TESTS_SH+=	t_modload
TESTS_SH+= 	t_klua_pr_52864
TESTS_SH+=	t_recmutex
TESTS_SH+=	t_sysmon_wdog
TESTS_SH+=	t_malloc_align
TESTS_SH+=	t_mbuf_jumbo
TESTS_SH+=	t_midi
TESTS_SH+=	t_taskqueue
TESTS_SH+=	t_threadpool
TESTS_SH+=	t_wlan

PROGS=		h_devwait
PROGS+=		h_kmem_load
PROGS+=		h_midi
MAN.h_devwait=	# none
MAN.h_kmem_load=	# none
MAN.h_midi=	# none
BINDIR=		${TESTSDIR}
LDADD.h_devwait=	-lpthread
DPADD.h_devwait=	${LIBPTHREAD}

.if ${MACHINE} == "amd64"
PROGS+=		h_linux_ioctl
MAN.h_linux_ioctl=	# none
.if ${MKCOMPAT} != "no"
PROGS+=		h_linux_ioctl32
MAN.h_linux_ioctl32=	# none
COPTS.h_linux_ioctl32.c+=	-m32
CPPFLAGS.h_linux_ioctl32.c+=	-I${.CURDIR}
LDFLAGS.h_linux_ioctl32+=	-m32
CLEANFILES+=	h_linux_ioctl32.c
h_linux_ioctl32.c: h_linux_ioctl.c
	ln -sf ${.ALLSRC} ${.TARGET}
.endif
.endif

SUBDIR=		k_helper
SUBDIR+=	k_helper2
SUBDIR+=	k_helper3
SUBDIR+=	k_uvm
SUBDIR+=	affinity_tester
SUBDIR+=	kmem_load
SUBDIR+=	kmem_tester
SUBDIR+=	pmap_tester
SUBDIR+=	reclaim_tester
SUBDIR+=	contig_tester
SUBDIR+=	ipi_tester
SUBDIR+=	modmap_tester
SUBDIR+=	uncached_tester
SUBDIR+=	psz_tester
SUBDIR+=	callout_tester
SUBDIR+=	detach_tester
SUBDIR+=	midi_tester
SUBDIR+=	bpf_write_tester
SUBDIR+=	copy_nofault_tester
SUBDIR+=	linkset_tester
SUBDIR+=	recmutex_tester
SUBDIR+=	malloc_align_tester
SUBDIR+=	mbuf_jumbo_tester
SUBDIR+=	taskqueue_tester
SUBDIR+=	threadpool_tester
SUBDIR+=	ufetchstore
SUBDIR+=	uvm_pin_tester
SUBDIR+=	uvm_mirror_tester
SUBDIR+=	wdog_tester
SUBDIR+=	wlan_tester
.if ${MACHINE} == "amd64"
TESTS_SH+=	t_msi
SUBDIR+=	x86_pte_tester
SUBDIR+=	cacheattr_tester
SUBDIR+=	linux_mm_tester
SUBDIR+=	linux_ioctl_tester
SUBDIR+=	linux_acpi_tester
SUBDIR+=	msi_tester
SUBDIR+=	tc_tester
.endif

.include <bsd.test.mk>
