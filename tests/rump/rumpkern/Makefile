# $NetBSD: Makefile,v 1.20 2023/08/09 08:22:33 riastradh Exp $

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/rump/rumpkern

TESTS_C=	t_callout_lock
TESTS_C+=	t_copy
TESTS_C+=	t_kern
TESTS_C+=	t_kvprintf
TESTS_C+=	t_lwproc
TESTS_C+=	t_modcmd
TESTS_C+=	t_modlinkset
TESTS_C+=	t_ndprobe
TESTS_C+=	t_kmem
TESTS_C+=	t_pool
TESTS_C+=	t_pool_grow
TESTS_C+=	t_recmutex
TESTS_C+=	t_signals
TESTS_C+=	t_sysctl_tree
TESTS_C+=	t_taskqueue
TESTS_C+=	t_threads
TESTS_C+=	t_threadpool
TESTS_C+=	t_tsleep
TESTS_C+=	t_workqueue
TESTS_C+=	t_vm
TESTS_C+=	t_vmem
TESTS_C+=	t_xcall

TESTS_SH=	t_sp

SUBDIR+=	h_client h_server

LDADD.t_modlinkset+=	-lukfs -lrumpdev_disk -lrumpdev -lrumpfs_msdos 
LDADD.t_modlinkset+=	-lrumpfs_cd9660 ${LIBRUMPBASE}
LDADD.t_ndprobe+=	-lrumpnet_shmif -lrumpnet_netinet6
LDADD.t_ndprobe+=	-lrumpnet_netinet -lrumpnet_net
LDADD.t_ndprobe+=	-lrumpnet
LDADD+=			${LIBRUMPBASE}

PROGDPLIBS+=	kernspace	${.CURDIR}/../kernspace
LDADD+=		-lrump

WARNS=	4

.include <bsd.test.mk>
