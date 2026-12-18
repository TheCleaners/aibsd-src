# crypt, encrypt and setkey (POSIX <unistd.h>, <stdlib.h>), in libc
# since POSIX.1-2024's c17 -l c must provide them; libcrypt remains
# as an empty library.  The password hash methods and pw_gensalt(3)
# come along, as crypt(3) dispatches to them.

.PATH: ${.CURDIR}/crypt

CRYPT_SRCS=	crypt.c md5crypt.c bcrypt.c crypt-sha1.c crypt_util.c pw_gensalt.c \
		hmac_sha1.c

.if (defined(MKARGON2) && ${MKARGON2} != "no")
ARGON2DIR=	${NETBSDSRCDIR}/external/apache2/argon2
.PATH: ${ARGON2DIR}/dist/phc-winner-argon2/src \
	${ARGON2DIR}/dist/phc-winner-argon2/src/blake2
CRYPT_ARGON2=	-DHAVE_ARGON2
CRYPT_SRCS+=	crypt-argon2.c
.  for src in argon2.c core.c blake2b.c encoding.c ref.c
CRYPT_SRCS+=	${src}
COPTS.${src}+=	-fvisibility=hidden
.  endfor
.  for src in crypt-argon2.c pw_gensalt.c argon2.c core.c blake2b.c encoding.c ref.c
CPPFLAGS.${src}+=	-DARGON2_NO_THREADS \
			-I${ARGON2DIR}/dist/phc-winner-argon2/include
.  endfor
.endif

SRCS+=	${CRYPT_SRCS}
# keep the internals (argon2, blake2, helpers) out of the way of
# programs that define the same names when linking statically
.for src in ${CRYPT_SRCS}
CPPFLAGS.${src}+=	-include ${.CURDIR}/crypt/crypt_namespace.h ${CRYPT_ARGON2}
.endfor

# XXXGCC12 - init_perm() takes a larger array than IE3264[] is, but
# it doesn't need more.
COPTS.crypt.c+=	${CC_WNO_STRINGOP_OVERFLOW}

MAN+=	crypt.3 pw_gensalt.3
MLINKS+=crypt.3 encrypt.3 crypt.3 setkey.3
