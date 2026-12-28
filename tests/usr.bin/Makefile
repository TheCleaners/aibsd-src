#	$NetBSD: Makefile,v 1.45 2026/01/30 09:01:08 wiz Exp $
#

.include <bsd.own.mk>

TESTSDIR=       ${TESTSBASE}/usr.bin

TESTS_SUBDIRS=	awk basename bzip2 cc clinfo cmp compress config cpio col ctfconvert \
		cut \
		diff diff3 dirname error find fstat ftp gcov gdb grep gzip id \
		indent infocmp jot ld locale m4 make mixerctl mkdep mtree \
		nbperf netpgpkeys netpgpverify nproc patch pkill pr printf pwhash \
		realpath refer rpcgen rump_server \
		shmif_dumpbus shmif_pcapin sdiff sed sort stat stdout \
		tar timeout tmux tr unifdef uniq vmstat xlint ztest

.if ${MKCXX} != "no"
TESTS_SUBDIRS+=	c++
.endif

.if ${MKLLVM:Uno} != "no"
TESTS_SUBDIRS+=	clang
.endif

.if ${MKKYUA} != "no" && ${MKCXX} != "no"
TESTS_SUBDIRS+=	kyua
.endif

.include <bsd.test.mk>
