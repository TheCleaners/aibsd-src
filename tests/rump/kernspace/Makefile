#	$NetBSD: Makefile,v 1.7 2018/12/24 21:42:05 thorpej Exp $
#

.include <bsd.own.mk>

LIB=	kernspace
SRCS=	thread.c threadpool.c busypage.c tsleep.c alloc.c lockme.c \
	workqueue.c sendsig.c taskqueue.c recmutex.c mbuf_jumbo.c callout_lock.c \
	bpf_write.c kvprintf.c ndprobe.c kmem.c pool.c pool_grow.c vmem.c \
	xcall.c

RUMPTOP=${NETBSDSRCDIR}/sys/rump

LIBISPRIVATE=

.include "${RUMPTOP}/Makefile.rump"
.include <bsd.lib.mk>
.include <bsd.klinks.mk>
