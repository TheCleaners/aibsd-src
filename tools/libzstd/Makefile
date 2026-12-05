#	$NetBSD$
#
# zstd for the host tools (LLVM's compressed sections), from the tree's
# zstd: the sources external/bsd/zstd/lib builds, in portable C (no
# assembler, which is for one host architecture), single-threaded.

HOSTLIB=	zstd

.include <bsd.hostinit.mk>

ZSTDLIB=	${NETBSDSRCDIR}/external/bsd/zstd/dist/lib
.PATH:		${ZSTDLIB}/decompress ${ZSTDLIB}/dictBuilder \
		${ZSTDLIB}/common ${ZSTDLIB}/compress

SRCS=	cover.c debug.c divsufsort.c entropy_common.c error_private.c \
	fastcover.c fse_compress.c fse_decompress.c hist.c huf_compress.c \
	huf_decompress.c pool.c threading.c xxhash.c zdict.c zstd_common.c \
	zstd_compress.c zstd_compress_literals.c \
	zstd_compress_sequences.c zstd_compress_superblock.c zstd_ddict.c \
	zstd_decompress.c zstd_decompress_block.c zstd_double_fast.c \
	zstd_fast.c zstd_lazy.c zstd_ldm.c zstd_preSplit.c zstd_opt.c \
	zstdmt_compress.c

HOST_CPPFLAGS+=	-I${ZSTDLIB} -DZSTD_DISABLE_ASM

.include <bsd.hostlib.mk>
