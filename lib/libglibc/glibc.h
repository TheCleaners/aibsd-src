/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _GLIBC_H_
#define _GLIBC_H_

#include <sys/types.h>

#include <errno.h>
#include <locale.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include <compat/linux/common/linux_errno.h>

/*
 * Define what a library that was linked with glibc knows as "name".  In
 * here it is called gl_name, so that "name" is always our own function.
 * The version is one for all, and hidden: ld.elf_so finds these functions
 * by name for such libraries, and ld doesn't for programs of ours.
 */
#define	GLIBC_NAME(name)						\
	__asm__(".symver gl_" #name "," #name "@GLIBC_2.2.5")
#define	GLIBC(type, name, args)						\
	type gl_##name args;						\
	GLIBC_NAME(name);						\
	type gl_##name args

/* Another name of a function in the same file. */
#define	GLIBC_ALIAS(alias, name)					\
	__asm__(".globl gl_" #alias "\n\t"				\
		".type gl_" #alias ",@function\n\t"			\
		".set gl_" #alias ",gl_" #name "\n\t"			\
		".symver gl_" #alias "," #alias "@GLIBC_2.2.5")

/* Wrappers that have to do with errno only. */
#define	GLIBC1(type, name, a)						\
	GLIBC(type, name, (a x)) { return E(name(x)); }
#define	GLIBC2(type, name, a, b)					\
	GLIBC(type, name, (a x, b y)) { return E(name(x, y)); }
#define	GLIBC3(type, name, a, b, c)					\
	GLIBC(type, name, (a x, b y, c z)) { return E(name(x, y, z)); }
#define	GLIBC4(type, name, a, b, c, d)					\
	GLIBC(type, name, (a x, b y, c z, d w))				\
	{ return E(name(x, y, z, w)); }

/* The errno of Linux code.  Not where a signal handler had to allocate it. */
extern _Thread_local int gl_errno [[gnu::tls_model("initial-exec")]];

int	gl_from_errno(int);
int	gl_to_errno(int);

/* Call something of ours, and leave what it says in the other errno. */
#define	E(expr) ({							\
	int *errp_ = &errno, err_ = *errp_;				\
	*errp_ = 0;							\
	__auto_type ret_ = (expr);					\
	if (*errp_ != 0)						\
		gl_errno = gl_from_errno(*errp_);			\
	*errp_ = err_;							\
	ret_;								\
})

#define	FAIL(e)	(gl_errno = LINUX_##e, -1)

/* Say on stderr what is missing; only the first time, or to end with it. */
void	gl_missing(const char *, ...) __printflike(1, 2);
void	gl_die(const char *, ...) __printflike(1, 2) __dead;
#define	MISSING(...) do {						\
	static bool said_;						\
	if (!said_) {							\
		said_ = true;						\
		gl_missing(__VA_ARGS__);				\
	}								\
} while (0)

/* Flag bits of Linux, and ours. */
struct gl_bits {
	unsigned int	l, n;
};
unsigned int gl_to_bits(const struct gl_bits *, size_t, unsigned int,
    unsigned int *);
unsigned int gl_from_bits(const struct gl_bits *, size_t, unsigned int);

/* file.c */
int	gl_to_oflags(int);
int	gl_from_oflags(int);
struct lstat {
	uint64_t	st_dev, st_ino, st_nlink;
	uint32_t	st_mode, st_uid, st_gid, st_pad0;
	uint64_t	st_rdev;
	int64_t		st_size, st_blksize, st_blocks;
	int64_t		st_times[6];
	int64_t		st_unused[3];
};
struct stat;
int	gl_from_stat(int, const struct stat *, struct lstat *);

/* signal.c */
typedef struct {
	uint64_t	bits[16];
} lsigset_t;
int	gl_to_signo(int);
int	gl_from_signo(int);
void	gl_to_sigset(const lsigset_t *, sigset_t *);
int	gl_from_status(int);

/* locale.c */
struct llocale;
locale_t gl_native_locale(struct llocale *);

/* time.c */
clockid_t gl_to_clock(int);

/* stdio.c */
const char *gl_format(const char *, char **);

/* pthread.c */
int	gl_futex(const volatile void *, int, int, const struct timespec *, int);
int	gl_tid(void);

#endif /* _GLIBC_H_ */
