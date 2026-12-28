/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/* Files, directories, ioctl(2) and memory maps. */

#include "glibc.h"

#include <sys/param.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/uio.h>

#include <dirent.h>
#include <fcntl.h>
#include <ftw.h>
#include <libgen.h>
#include <limits.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <utime.h>

#define	L_O_CREAT	0x40
#define	L_O_TMPFILE	0x400000

static const struct gl_bits oflags[] = {
	{ 0x000001,	O_WRONLY },
	{ 0x000002,	O_RDWR },
	{ 0x000040,	O_CREAT },
	{ 0x000080,	O_EXCL },
	{ 0x000100,	O_NOCTTY },
	{ 0x000200,	O_TRUNC },
	{ 0x000400,	O_APPEND },
	{ 0x000800,	O_NONBLOCK },
	{ 0x101000,	O_SYNC },
	{ 0x001000,	O_DSYNC },
	{ 0x002000,	O_ASYNC },
	{ 0x004000,	O_DIRECT },
	{ 0x008000,	0 },		/* O_LARGEFILE */
	{ 0x010000,	O_DIRECTORY },
	{ 0x020000,	O_NOFOLLOW },
	{ 0x040000,	0 },		/* O_NOATIME */
	{ 0x080000,	O_CLOEXEC },
	{ 0x200000,	0 },		/* O_PATH */
};

int
gl_to_oflags(int l)
{

	return (int)gl_to_bits(oflags, __arraycount(oflags), (unsigned int)l,
	    NULL);
}

int
gl_from_oflags(int f)
{

	return (int)gl_from_bits(oflags, __arraycount(oflags),
	    (unsigned int)f);
}

GLIBC(int, openat, (int fd, const char *path, int flags, ...))
{
	mode_t m = 0;
	va_list ap;

	if (flags & L_O_TMPFILE)
		return FAIL(EOPNOTSUPP);
	if (flags & L_O_CREAT) {
		va_start(ap, flags);
		m = va_arg(ap, mode_t);
		va_end(ap);
	}
	return E(openat(fd, path, gl_to_oflags(flags), m));
}
GLIBC_ALIAS(openat64, openat);

GLIBC(int, open, (const char *path, int flags, ...))
{
	mode_t m = 0;
	va_list ap;

	if (flags & L_O_CREAT) {
		va_start(ap, flags);
		m = va_arg(ap, mode_t);
		va_end(ap);
	}
	return gl_openat(AT_FDCWD, path, flags, m);
}
GLIBC_ALIAS(open64, open);

GLIBC(int, __open_2, (const char *path, int flags))
{

	if (flags & (L_O_CREAT | L_O_TMPFILE))
		gl_die("open: O_CREAT without a mode");
	return gl_openat(AT_FDCWD, path, flags);
}
GLIBC_ALIAS(__open64_2, __open_2);

GLIBC2(int, creat, const char *, mode_t)
GLIBC_ALIAS(creat64, creat);
GLIBC1(int, close, int)
GLIBC3(ssize_t, read, int, void *, size_t)
GLIBC3(ssize_t, write, int, const void *, size_t)
GLIBC4(ssize_t, pread, int, void *, size_t, off_t)
GLIBC_ALIAS(pread64, pread);
GLIBC4(ssize_t, pwrite, int, const void *, size_t, off_t)
GLIBC_ALIAS(pwrite64, pwrite);
GLIBC3(ssize_t, readv, int, const struct iovec *, int)
GLIBC3(ssize_t, writev, int, const struct iovec *, int)
GLIBC3(off_t, lseek, int, off_t, int)
GLIBC_ALIAS(lseek64, lseek);
GLIBC1(int, dup, int)
GLIBC2(int, dup2, int, int)
GLIBC1(int, pipe, int *)
GLIBC1(int, fsync, int)
GLIBC1(int, fdatasync, int)
GLIBC2(int, ftruncate, int, off_t)
GLIBC_ALIAS(ftruncate64, ftruncate);
GLIBC2(int, truncate, const char *, off_t)
GLIBC_ALIAS(truncate64, truncate);
GLIBC1(int, unlink, const char *)
GLIBC1(int, rmdir, const char *)
GLIBC2(int, mkdir, const char *, mode_t)
GLIBC2(int, mkfifo, const char *, mode_t)
GLIBC2(int, link, const char *, const char *)
GLIBC2(int, symlink, const char *, const char *)
GLIBC1(int, chdir, const char *)
GLIBC1(int, fchdir, int)
GLIBC2(int, chmod, const char *, mode_t)
GLIBC2(int, fchmod, int, mode_t)
GLIBC3(int, chown, const char *, uid_t, gid_t)
GLIBC3(int, lchown, const char *, uid_t, gid_t)
GLIBC3(int, fchown, int, uid_t, gid_t)
GLIBC2(int, access, const char *, int)
GLIBC3(ssize_t, readlink, const char *, char *, size_t)
GLIBC4(ssize_t, readlinkat, int, const char *, char *, size_t)
GLIBC2(char *, getcwd, char *, size_t)
GLIBC1(int, mkstemp, char *)
GLIBC_ALIAS(mkstemp64, mkstemp);
GLIBC1(char *, mkdtemp, char *)
GLIBC1(int, isatty, int)
GLIBC2(int, flock, int, int)
GLIBC2(int, utime, const char *, const struct utimbuf *)
GLIBC1(int, chroot, const char *)

GLIBC(char *, realpath, (const char *path, char *buf))
{

	return E(realpath(path, buf));
}

GLIBC(char *, __realpath_chk, (const char *path, char *buf, size_t len))
{

	if (len < PATH_MAX)
		gl_die("buffer overflow detected");
	return gl_realpath(path, buf);
}

GLIBC(int, dup3, (int fd, int new, int flags))
{

	return E(dup3(fd, new, gl_to_oflags(flags)));
}

GLIBC(int, pipe2, (int *fd, int flags))
{

	return E(pipe2(fd, gl_to_oflags(flags)));
}

/* The linker warns of the other name. */
char	*plain_mktemp(char *) __RENAME(_mktemp);

GLIBC(char *, mktemp, (char *s))
{

	if (E(plain_mktemp(s)) == NULL)
		*s = '\0';
	return s;
}

/* The flags for the *at() functions. */
#define	L_AT_SYMLINK_NOFOLLOW	0x100
#define	L_AT_EACCESS		0x200	/* and AT_REMOVEDIR */
#define	L_AT_SYMLINK_FOLLOW	0x400
#define	L_AT_NO_AUTOMOUNT	0x800
#define	L_AT_EMPTY_PATH		0x1000

GLIBC(int, faccessat, (int fd, const char *path, int m, int flags))
{

	return E(faccessat(fd, path, m,
	    (flags & L_AT_EACCESS ? AT_EACCESS : 0) |
	    (flags & L_AT_SYMLINK_NOFOLLOW ? AT_SYMLINK_NOFOLLOW : 0)));
}

GLIBC(int, unlinkat, (int fd, const char *path, int flags))
{

	return E(unlinkat(fd, path, flags & L_AT_EACCESS ? AT_REMOVEDIR : 0));
}

GLIBC(int, fchmodat, (int fd, const char *path, mode_t m, int flags))
{

	return E(fchmodat(fd, path, m,
	    flags & L_AT_SYMLINK_NOFOLLOW ? AT_SYMLINK_NOFOLLOW : 0));
}

GLIBC(int, utimensat, (int fd, const char *path, const struct timespec *ts,
    int flags))
{

	/* UTIME_NOW and UTIME_OMIT are the same. */
	if (path == NULL)
		return E(futimens(fd, ts));
	return E(utimensat(fd, path, ts,
	    flags & L_AT_SYMLINK_NOFOLLOW ? AT_SYMLINK_NOFOLLOW : 0));
}

GLIBC(int, utimes, (const char *path, const struct timeval *tv))
{

	return E(utimes(path, tv));
}

/*
 * The driver of NVIDIA's has a fixed number on Linux, by which its
 * libraries know it.  Ours gets one when it is loaded.
 */
#define	L_NVIDIA_MAJOR	195

static dev_t
from_dev(dev_t dev, mode_t mode)
{
	const uint64_t ma = major(dev), mi = minor(dev);

	if (S_ISCHR(mode)) {
		static _Atomic(devmajor_t) nvidia = NODEVMAJOR;
		devmajor_t m = nvidia;

		if (m == NODEVMAJOR)
			nvidia = m = getdevmajor("nvidia", S_IFCHR);
		if (m != NODEVMAJOR && ma == (uint64_t)m)
			return ((uint64_t)L_NVIDIA_MAJOR << 8) | mi;
	}
	return (ma & 0xfffff000) << 32 | (ma & 0xfff) << 8 |
	    (mi & ~(uint64_t)0xff) << 12 | (mi & 0xff);
}

int
gl_from_stat(int r, const struct stat *st, struct lstat *l)
{

	if (r != 0)
		return r;
	memset(l, 0, sizeof(*l));
	l->st_dev = from_dev(st->st_dev, 0);
	l->st_ino = st->st_ino;
	l->st_nlink = st->st_nlink;
	l->st_mode = st->st_mode;
	l->st_uid = st->st_uid;
	l->st_gid = st->st_gid;
	l->st_rdev = S_ISCHR(st->st_mode) || S_ISBLK(st->st_mode) ?
	    from_dev(st->st_rdev, st->st_mode) : 0;
	l->st_size = st->st_size;
	l->st_blksize = st->st_blksize;
	l->st_blocks = st->st_blocks;
	l->st_times[0] = st->st_atim.tv_sec;
	l->st_times[1] = st->st_atim.tv_nsec;
	l->st_times[2] = st->st_mtim.tv_sec;
	l->st_times[3] = st->st_mtim.tv_nsec;
	l->st_times[4] = st->st_ctim.tv_sec;
	l->st_times[5] = st->st_ctim.tv_nsec;
	return 0;
}

GLIBC(int, stat, (const char *path, struct lstat *l))
{
	struct stat st;

	return gl_from_stat(E(stat(path, &st)), &st, l);
}
GLIBC_ALIAS(stat64, stat);

GLIBC(int, lstat, (const char *path, struct lstat *l))
{
	struct stat st;

	return gl_from_stat(E(lstat(path, &st)), &st, l);
}
GLIBC_ALIAS(lstat64, lstat);

GLIBC(int, fstat, (int fd, struct lstat *l))
{
	struct stat st;

	return gl_from_stat(E(fstat(fd, &st)), &st, l);
}
GLIBC_ALIAS(fstat64, fstat);

GLIBC(int, fstatat, (int fd, const char *path, struct lstat *l, int flags))
{
	struct stat st;

	if ((flags & L_AT_EMPTY_PATH) && *path == '\0') {
		if (fd != AT_FDCWD)
			return gl_fstat(fd, l);
		path = ".";
	}
	return gl_from_stat(E(fstatat(fd, path, &st,
	    flags & L_AT_SYMLINK_NOFOLLOW ? AT_SYMLINK_NOFOLLOW : 0)), &st, l);
}
GLIBC_ALIAS(fstatat64, fstatat);

/* Before glibc 2.33; the version is that of the structure, there is one. */
GLIBC(int, __xstat, (int v, const char *path, struct lstat *l))
{

	struct stat st;

	return gl_from_stat(E(stat(path, &st)), &st, l);
}
GLIBC_ALIAS(__xstat64, __xstat);

GLIBC(int, __lxstat, (int v, const char *path, struct lstat *l))
{

	return gl_lstat(path, l);
}
GLIBC_ALIAS(__lxstat64, __lxstat);

GLIBC(int, __fxstat, (int v, int fd, struct lstat *l))
{

	return gl_fstat(fd, l);
}
GLIBC_ALIAS(__fxstat64, __fxstat);

GLIBC(int, __fxstatat, (int v, int fd, const char *path, struct lstat *l,
    int flags))
{

	return gl_fstatat(fd, path, l, flags);
}
GLIBC_ALIAS(__fxstatat64, __fxstatat);

GLIBC(int, mknod, (const char *path, mode_t m, uint64_t dev))
{
	uint64_t ma = (dev >> 32 & 0xfffff000) | (dev >> 8 & 0xfff);
	const uint64_t mi = (dev >> 12 & 0xffffff00) | (dev & 0xff);

	if (ma == L_NVIDIA_MAJOR && S_ISCHR(m)) {
		const devmajor_t nv = getdevmajor("nvidia", S_IFCHR);

		if (nv == NODEVMAJOR)
			return FAIL(ENXIO);
		ma = (uint64_t)nv;
	}
	return E(mknod(path, m, makedev(ma, mi)));
}

GLIBC(int, __xmknod, (int v, const char *path, mode_t m, uint64_t *dev))
{

	return gl_mknod(path, m, *dev);
}

struct lstatfs {
	int64_t		f_type, f_bsize;
	uint64_t	f_blocks, f_bfree, f_bavail, f_files, f_ffree;
	int		f_fsid[2];
	int64_t		f_namelen, f_frsize, f_flags, f_spare[4];
};

struct lstatvfs {
	uint64_t	f_bsize, f_frsize, f_blocks, f_bfree, f_bavail;
	uint64_t	f_files, f_ffree, f_favail, f_fsid, f_flag, f_namemax;
	int		f_spare[6];
};

static int
to_statfs(int r, const struct statvfs *v, struct lstatfs *l)
{
	static const struct {
		const char	*name;
		int64_t		type;
	} types[] = {
		{ MOUNT_FFS,	0x00011954 },
		{ MOUNT_EXT2FS,	0xef53 },
		{ MOUNT_TMPFS,	0x01021994 },
		{ MOUNT_NFS,	0x6969 },
		{ MOUNT_MSDOS,	0x4d44 },
		{ MOUNT_PROCFS,	0x9fa0 },
		{ MOUNT_PTYFS,	0x1cd1 },
		{ MOUNT_CD9660,	0x9660 },
		{ MOUNT_ZFS,	0x2fc12fc1 },
	};

	if (r != 0)
		return r;
	memset(l, 0, sizeof(*l));
	for (size_t i = 0; i < __arraycount(types); i++) {
		if (strcmp(v->f_fstypename, types[i].name) == 0)
			l->f_type = types[i].type;
	}
	l->f_bsize = (int64_t)v->f_bsize;
	l->f_frsize = (int64_t)v->f_frsize;
	l->f_blocks = v->f_blocks;
	l->f_bfree = v->f_bfree;
	l->f_bavail = v->f_bavail;
	l->f_files = v->f_files;
	l->f_ffree = v->f_ffree;
	l->f_fsid[0] = v->f_fsidx.__fsid_val[0];
	l->f_fsid[1] = v->f_fsidx.__fsid_val[1];
	l->f_namelen = (int64_t)v->f_namemax;
	return 0;
}

GLIBC(int, statfs, (const char *path, struct lstatfs *l))
{
	struct statvfs v;

	return to_statfs(E(statvfs(path, &v)), &v, l);
}
GLIBC_ALIAS(statfs64, statfs);

GLIBC(int, fstatfs, (int fd, struct lstatfs *l))
{
	struct statvfs v;

	return to_statfs(E(fstatvfs(fd, &v)), &v, l);
}
GLIBC_ALIAS(fstatfs64, fstatfs);

static int
to_statvfs(int r, const struct statvfs *v, struct lstatvfs *l)
{

	if (r != 0)
		return r;
	memset(l, 0, sizeof(*l));
	l->f_bsize = v->f_bsize;
	l->f_frsize = v->f_frsize;
	l->f_blocks = v->f_blocks;
	l->f_bfree = v->f_bfree;
	l->f_bavail = v->f_bavail;
	l->f_files = v->f_files;
	l->f_ffree = v->f_ffree;
	l->f_favail = v->f_favail;
	l->f_fsid = v->f_fsid;
	l->f_flag = (v->f_flag & ST_RDONLY ? 1 : 0) |
	    (v->f_flag & ST_NOSUID ? 2 : 0);
	l->f_namemax = v->f_namemax;
	return 0;
}

GLIBC(int, statvfs, (const char *path, struct lstatvfs *l))
{
	struct statvfs v;

	return to_statvfs(E(statvfs(path, &v)), &v, l);
}
GLIBC_ALIAS(statvfs64, statvfs);

GLIBC(int, fstatvfs, (int fd, struct lstatvfs *l))
{
	struct statvfs v;

	return to_statvfs(E(fstatvfs(fd, &v)), &v, l);
}
GLIBC_ALIAS(fstatvfs64, fstatvfs);

GLIBC(int, posix_fallocate, (int fd, off_t off, off_t len))
{

	return gl_from_errno(posix_fallocate(fd, off, len));
}
GLIBC_ALIAS(posix_fallocate64, posix_fallocate);

GLIBC(int, fallocate, (int fd, int m, off_t off, off_t len))
{
	int e;

	switch (m) {
	case 0:
		if ((e = posix_fallocate(fd, off, len)) == 0)
			return 0;
		gl_errno = gl_from_errno(e);
		return -1;
	case 3:			/* PUNCH_HOLE | KEEP_SIZE */
		return E(fdiscard(fd, off, len));
	default:
		return FAIL(EOPNOTSUPP);
	}
}
GLIBC_ALIAS(fallocate64, fallocate);

GLIBC(int, posix_fadvise, (int fd, off_t off, off_t len, int advice))
{

	return gl_from_errno(posix_fadvise(fd, off, len, advice));
}
GLIBC_ALIAS(posix_fadvise64, posix_fadvise);

GLIBC(int, lockf, (int fd, int cmd, off_t len))
{

	/* F_ULOCK, F_LOCK, F_TLOCK and F_TEST are the same. */
	return E(lockf(fd, cmd, len));
}
GLIBC_ALIAS(lockf64, lockf);

struct lflock {
	short	l_type, l_whence;
	off_t	l_start, l_len;
	pid_t	l_pid;
};

static int
lock(int fd, int cmd, struct lflock *l)
{
	static const short to[] = { F_RDLCK, F_WRLCK, F_UNLCK };
	struct flock n;
	int r;

	if (l->l_type < 0 || l->l_type > 2)
		return FAIL(EINVAL);
	n.l_type = to[l->l_type];
	n.l_whence = l->l_whence;
	n.l_start = l->l_start;
	n.l_len = l->l_len;
	n.l_pid = l->l_pid;
	r = E(fcntl(fd, cmd, &n));
	if (r != -1 && (cmd == F_GETLK || cmd == F_OFD_GETLK)) {
		l->l_type = n.l_type == F_RDLCK ? 0 : n.l_type == F_WRLCK ?
		    1 : 2;
		l->l_whence = n.l_whence;
		l->l_start = n.l_start;
		l->l_len = n.l_len;
		l->l_pid = n.l_pid;
	}
	return r;
}

GLIBC(int, fcntl, (int fd, int cmd, ...))
{
	va_list ap;
	void *arg;
	int r;

	va_start(ap, cmd);
	arg = va_arg(ap, void *);
	va_end(ap);
	const int n = (int)(intptr_t)arg;

	switch (cmd) {
	case 0:
		return E(fcntl(fd, F_DUPFD, n));
	case 1:
		return E(fcntl(fd, F_GETFD));
	case 2:
		return E(fcntl(fd, F_SETFD, n));
	case 3:
		r = E(fcntl(fd, F_GETFL));
		return r == -1 ? -1 : gl_from_oflags(r);
	case 4:
		return E(fcntl(fd, F_SETFL, gl_to_oflags(n)));
	case 5:
		return lock(fd, F_GETLK, arg);
	case 6:
		return lock(fd, F_SETLK, arg);
	case 7:
		return lock(fd, F_SETLKW, arg);
	case 8:
		return E(fcntl(fd, F_SETOWN, n));
	case 9:
		return E(fcntl(fd, F_GETOWN));
	case 36:
		return lock(fd, F_OFD_GETLK, arg);
	case 37:
		return lock(fd, F_OFD_SETLK, arg);
	case 38:
		return lock(fd, F_OFD_SETLKW, arg);
	case 1030:
		return E(fcntl(fd, F_DUPFD_CLOEXEC, n));
	case 1033:
		return E(fcntl(fd, F_ADD_SEALS, n));
	case 1034:
		return E(fcntl(fd, F_GET_SEALS));
	default:
		MISSING("fcntl: command %d", cmd);
		return FAIL(EINVAL);
	}
}
GLIBC_ALIAS(fcntl64, fcntl);

/* Directories: the entry looks different, so the stream is ours. */
struct ldirent {
	uint64_t	d_ino;
	int64_t		d_off;
	uint16_t	d_reclen;
	uint8_t		d_type;
	char		d_name[256];
};

struct ldir {
	DIR		*dir;
	struct ldirent	ent;
};

static struct ldir *
wrap(DIR *dir)
{
	struct ldir *d;

	if (dir == NULL)
		return NULL;
	if ((d = calloc(1, sizeof(*d))) == NULL) {
		(void)closedir(dir);
		gl_errno = LINUX_ENOMEM;
		return NULL;
	}
	d->dir = dir;
	return d;
}

GLIBC(struct ldir *, opendir, (const char *path))
{

	return wrap(E(opendir(path)));
}

GLIBC(struct ldir *, fdopendir, (int fd))
{

	return wrap(E(fdopendir(fd)));
}

GLIBC(int, closedir, (struct ldir *d))
{
	const int r = E(closedir(d->dir));

	free(d);
	return r;
}

GLIBC(int, dirfd, (struct ldir *d))
{

	return dirfd(d->dir);
}

GLIBC(void, rewinddir, (struct ldir *d))
{

	rewinddir(d->dir);
	d->ent.d_off = 0;
}

GLIBC(struct ldirent *, readdir, (struct ldir *d))
{
	const struct dirent *e;
	size_t n;

	do {
		if ((e = E(readdir(d->dir))) == NULL)
			return NULL;
		n = e->d_namlen;
	} while (n >= sizeof(d->ent.d_name));	/* longer than any there */

	d->ent.d_ino = e->d_fileno;
	d->ent.d_off++;
	d->ent.d_reclen = (uint16_t)roundup(offsetof(struct ldirent, d_name) +
	    n + 1, 8);
	d->ent.d_type = e->d_type;
	memcpy(d->ent.d_name, e->d_name, n);
	d->ent.d_name[n] = '\0';
	return &d->ent;
}
GLIBC_ALIAS(readdir64, readdir);

GLIBC(int, alphasort, (const struct ldirent **a, const struct ldirent **b))
{

	return strcoll((*a)->d_name, (*b)->d_name);
}
GLIBC_ALIAS(alphasort64, alphasort);

GLIBC(int, scandir, (const char *path, struct ldirent ***list,
    int (*want)(const struct ldirent *),
    int (*cmp)(const struct ldirent **, const struct ldirent **)))
{
	struct ldirent **v = NULL, **nv, *e;
	size_t n = 0, max = 0;
	struct ldir *d;
	int err = 0;

	if ((d = gl_opendir(path)) == NULL)
		return -1;
	while ((e = gl_readdir(d)) != NULL) {
		if (want != NULL && !want(e))
			continue;
		if (n == max) {
			max = max == 0 ? 32 : 2 * max;
			if ((nv = realloc(v, max * sizeof(*v))) == NULL) {
				err = LINUX_ENOMEM;
				break;
			}
			v = nv;
		}
		if ((v[n] = malloc(sizeof(*e))) == NULL) {
			err = LINUX_ENOMEM;
			break;
		}
		*v[n++] = *e;
	}
	(void)gl_closedir(d);
	if (err != 0) {
		while (n > 0)
			free(v[--n]);
		free(v);
		gl_errno = err;
		return -1;
	}
	if (cmp != NULL && n > 1)
		qsort(v, n, sizeof(*v),
		    (int (*)(const void *, const void *))(void *)cmp);
	*list = v;
	return (int)n;
}
GLIBC_ALIAS(scandir64, scandir);

/* nftw(): the function has no argument of its own, so a thread's variable. */
typedef int (*walk_t)(const char *, const struct lstat *, int, struct FTW *);
static _Thread_local walk_t walk;

static int
walk1(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	static const int types[] = {
		[FTW_F] = 0, [FTW_D] = 1, [FTW_DNR] = 2, [FTW_NS] = 3,
		[FTW_SL] = 4, [FTW_DP] = 5, [FTW_SLN] = 6,
	};
	struct lstat l;

	(void)gl_from_stat(0, st, &l);
	return walk(path, &l, types[type], ftw);
}

GLIBC(int, nftw, (const char *path, walk_t fn, int fds, int flags))
{
	const walk_t o = walk;
	int r;

	if (flags & ~0xf)
		return FAIL(EINVAL);
	walk = fn;
	r = E(nftw(path, walk1, fds, (flags & 1 ? FTW_PHYS : 0) |
	    (flags & 2 ? FTW_MOUNT : 0) | (flags & 4 ? FTW_CHDIR : 0) |
	    (flags & 8 ? FTW_DEPTH : 0)));
	walk = o;
	return r;
}
GLIBC_ALIAS(nftw64, nftw);

/* Terminals. */
struct ltermios {
	uint32_t	c_iflag, c_oflag, c_cflag, c_lflag;
	uint8_t		c_line, c_cc[32];
	uint32_t	c_ispeed, c_ospeed;
};

static const struct gl_bits iflags[] = {
	{ 0x0001, IGNBRK }, { 0x0002, BRKINT }, { 0x0004, IGNPAR },
	{ 0x0008, PARMRK }, { 0x0010, INPCK }, { 0x0020, ISTRIP },
	{ 0x0040, INLCR }, { 0x0080, IGNCR }, { 0x0100, ICRNL },
	{ 0x0400, IXON }, { 0x0800, IXANY }, { 0x1000, IXOFF },
	{ 0x2000, IMAXBEL },
}, oflags_tty[] = {
	{ 0x0001, OPOST }, { 0x0004, ONLCR }, { 0x0008, OCRNL },
	{ 0x0010, ONOCR }, { 0x0020, ONLRET },
}, cflags[] = {
	{ 0x0030, CS8 }, { 0x0020, CS7 }, { 0x0010, CS6 },
	{ 0x0040, CSTOPB }, { 0x0080, CREAD }, { 0x0100, PARENB },
	{ 0x0200, PARODD }, { 0x0400, HUPCL }, { 0x0800, CLOCAL },
	{ 0x80000000, CRTSCTS },
}, lflags_tty[] = {
	{ 0x0001, ISIG }, { 0x0002, ICANON }, { 0x0008, ECHO },
	{ 0x0010, ECHOE }, { 0x0020, ECHOK }, { 0x0040, ECHONL },
	{ 0x0080, NOFLSH }, { 0x0100, TOSTOP }, { 0x0200, ECHOCTL },
	{ 0x0400, ECHOPRT }, { 0x0800, ECHOKE }, { 0x1000, FLUSHO },
	{ 0x4000, PENDIN }, { 0x8000, IEXTEN },
};

/* By Linux's index. */
static const int ccs[] = {
	VINTR, VQUIT, VERASE, VKILL, VEOF, VTIME, VMIN, -1, VSTART, VSTOP,
	VSUSP, VEOL, VREPRINT, VDISCARD, VWERASE, VLNEXT, VEOL2,
};

/* By Linux's code: 0 to 15, and from 0x1001. */
static const unsigned int speeds[] = {
	0, 50, 75, 110, 134, 150, 200, 300, 600, 1200, 1800, 2400, 4800, 9600,
	19200, 38400,
}, fast[] = {
	57600, 115200, 230400, 460800, 500000, 576000, 921600, 1000000,
	1152000, 1500000, 2000000, 2500000, 3000000, 3500000, 4000000,
};

static uint32_t
from_speed(speed_t s)
{

	for (size_t i = 0; i < __arraycount(speeds); i++) {
		if (speeds[i] == s)
			return (uint32_t)i;
	}
	for (size_t i = 0; i < __arraycount(fast); i++) {
		if (fast[i] == s)
			return (uint32_t)(0x1001 + i);
	}
	return 15;
}

static speed_t
to_speed(uint32_t c)
{

	if (c < __arraycount(speeds))
		return speeds[c];
	if (c - 0x1001 < __arraycount(fast))
		return fast[c - 0x1001];
	return 38400;
}

#define	TO(t, v)	gl_to_bits(t, __arraycount(t), v, NULL)
#define	FROM(t, v)	gl_from_bits(t, __arraycount(t), v)

GLIBC(int, tcgetattr, (int fd, struct ltermios *l))
{
	struct termios t;

	if (E(tcgetattr(fd, &t)) == -1)
		return -1;
	memset(l, 0, sizeof(*l));
	l->c_iflag = FROM(iflags, t.c_iflag);
	l->c_oflag = FROM(oflags_tty, t.c_oflag);
	l->c_cflag = FROM(cflags, t.c_cflag & ~(tcflag_t)CSIZE);
	l->c_cflag &= ~(uint32_t)0x30;
	switch (t.c_cflag & CSIZE) {
	case CS8:
		l->c_cflag |= 0x30;
		break;
	case CS7:
		l->c_cflag |= 0x20;
		break;
	case CS6:
		l->c_cflag |= 0x10;
		break;
	}
	l->c_lflag = FROM(lflags_tty, t.c_lflag);
	for (size_t i = 0; i < __arraycount(ccs); i++) {
		if (ccs[i] != -1)
			l->c_cc[i] = t.c_cc[ccs[i]] == _POSIX_VDISABLE ? 0 :
			    t.c_cc[ccs[i]];
	}
	l->c_ispeed = from_speed(cfgetispeed(&t));
	l->c_ospeed = from_speed(cfgetospeed(&t));
	l->c_cflag |= l->c_ospeed;
	return 0;
}

GLIBC(int, tcsetattr, (int fd, int how, const struct ltermios *l))
{
	struct termios t;

	if (E(tcgetattr(fd, &t)) == -1)
		return -1;
	t.c_iflag = TO(iflags, l->c_iflag);
	t.c_oflag = TO(oflags_tty, l->c_oflag);
	t.c_cflag = TO(cflags, l->c_cflag);
	t.c_lflag = TO(lflags_tty, l->c_lflag);
	for (size_t i = 0; i < __arraycount(ccs); i++) {
		/* VMIN and VTIME are counts, 0 is one. */
		if (ccs[i] != -1)
			t.c_cc[ccs[i]] = l->c_cc[i] == 0 && i != 5 && i != 6 ?
			    _POSIX_VDISABLE : l->c_cc[i];
	}
	cfsetispeed(&t, to_speed(l->c_cflag & 0x100f));
	cfsetospeed(&t, to_speed(l->c_cflag & 0x100f));
	/* TCSANOW, TCSADRAIN and TCSAFLUSH are the same. */
	return E(tcsetattr(fd, how, &t));
}

/*
 * A command says in its two highest bits if the argument is read or
 * written, the other way round than ours.  Drivers that came from Linux
 * see their commands as we would have written them, and one without
 * either bit as it is.
 */
#define	L_IOC_WRITE	0x40000000U
#define	L_IOC_READ	0x80000000U

GLIBC(int, ioctl, (int fd, unsigned long lcmd, ...))
{
	const uint32_t cmd = (uint32_t)lcmd;
	unsigned long n;
	va_list ap;
	void *arg;

	va_start(ap, lcmd);
	arg = va_arg(ap, void *);
	va_end(ap);

	if (cmd & (L_IOC_WRITE | L_IOC_READ)) {
		/* There are 14 bits for the size, and 13 of them are ours. */
		if (cmd & IOC_VOID) {
			MISSING("ioctl: command 0x%x", cmd);
			return FAIL(EINVAL);
		}
		n = cmd & ~(L_IOC_WRITE | L_IOC_READ);
		if (cmd & L_IOC_WRITE)
			n |= IOC_IN;
		if (cmd & L_IOC_READ)
			n |= IOC_OUT;
		return E(ioctl(fd, n, arg));
	}

	switch (cmd) {
	case 0x5401:
		return gl_tcgetattr(fd, arg);
	case 0x5402:
	case 0x5403:
	case 0x5404:
		return gl_tcsetattr(fd, (int)(cmd - 0x5402), arg);
	case 0x540f:
		return E(ioctl(fd, TIOCGPGRP, arg));
	case 0x5410:
		return E(ioctl(fd, TIOCSPGRP, arg));
	case 0x5413:
		return E(ioctl(fd, TIOCGWINSZ, arg));
	case 0x5414:
		return E(ioctl(fd, TIOCSWINSZ, arg));
	case 0x541b:
		return E(ioctl(fd, FIONREAD, arg));
	case 0x5421:
		return E(ioctl(fd, FIONBIO, arg));
	case 0x5450:
		return E(ioctl(fd, FIONCLEX));
	case 0x5451:
		return E(ioctl(fd, FIOCLEX));
	case 0x5452:
		return E(ioctl(fd, FIOASYNC, arg));
	}
	if ((cmd & 0xffffff00) == 0x5400 || (cmd & 0xffffff00) == 0x8900) {
		MISSING("ioctl: command 0x%x", cmd);
		return FAIL(ENOTTY);
	}
	return E(ioctl(fd, cmd, arg));
}

/* Memory. */
#define	L_MAP_SHARED		0x01
#define	L_MAP_PRIVATE		0x02
#define	L_MAP_SHARED_VALIDATE	0x03
#define	L_MAP_TYPE		0x0f
#define	L_MAP_FIXED		0x10
#define	L_MAP_ANONYMOUS		0x20
#define	L_MAP_32BIT		0x40
#define	L_MAP_LOCKED		0x2000
#define	L_MAP_NORESERVE		0x4000
#define	L_MAP_POPULATE		0x8000
#define	L_MAP_HUGETLB		0x40000
#define	L_MAP_FIXED_NOREPLACE	0x100000

GLIBC(void *, mmap, (void *addr, size_t len, int prot, int lflags, int fd,
    off_t off))
{
	int flags;
	void *p;

	switch (lflags & L_MAP_TYPE) {
	case L_MAP_SHARED:
	case L_MAP_SHARED_VALIDATE:
		flags = MAP_SHARED;
		break;
	case L_MAP_PRIVATE:
		flags = MAP_PRIVATE;
		break;
	default:
		(void)FAIL(EINVAL);
		return MAP_FAILED;
	}
	/* As if none had been set aside. */
	if (lflags & L_MAP_HUGETLB) {
		(void)FAIL(ENOMEM);
		return MAP_FAILED;
	}
	if (lflags & L_MAP_NORESERVE)
		flags |= MAP_NORESERVE;
	if (lflags & L_MAP_LOCKED)
		flags |= MAP_WIRED;
	prot &= PROT_READ | PROT_WRITE | PROT_EXEC;
	if (lflags & L_MAP_ANONYMOUS) {
		flags |= MAP_ANONYMOUS;
		fd = -1;
		off = 0;
		/*
		 * Linux lets anything be done later with mprotect(2); PaX
		 * MPROTECT wants to know beforehand.
		 */
		prot |= PROT_MPROTECT(PROT_READ | PROT_WRITE | PROT_EXEC);
	}

	if ((lflags & (L_MAP_FIXED | L_MAP_FIXED_NOREPLACE)) == L_MAP_FIXED)
		return E(mmap(addr, len, prot, flags | MAP_FIXED, fd, off));

	if (lflags & L_MAP_FIXED_NOREPLACE) {
		p = E(mmap(addr, len, prot, flags | MAP_TRYFIXED, fd, off));
		if (p != MAP_FAILED && p != addr) {
			(void)munmap(p, len);
			(void)FAIL(EEXIST);
			return MAP_FAILED;
		}
		return p;
	}

	if (lflags & L_MAP_32BIT) {
		/* The second gigabyte is what Linux takes it from. */
		const uintptr_t top = (uintptr_t)1 << 31;
		const uintptr_t step = MAX(roundup(len, 1U << 20), 1U << 20);

		for (uintptr_t a = top / 2; len <= top / 2 && a <= top - len;
		     a += step) {
			p = E(mmap((void *)a, len, prot, flags | MAP_TRYFIXED,
			    fd, off));
			if (p == MAP_FAILED || (uintptr_t)p + len <= top)
				return p;
			(void)munmap(p, len);
		}
		(void)FAIL(ENOMEM);
		return MAP_FAILED;
	}

	p = E(mmap(addr, len, prot, flags, fd, off));
	if (p != MAP_FAILED && (lflags & L_MAP_POPULATE))
		(void)madvise(p, len, MADV_WILLNEED);
	return p;
}
GLIBC_ALIAS(mmap64, mmap);

GLIBC(int, munmap, (void *p, size_t len))
{

	return E(munmap(p, len));
}

GLIBC3(int, mprotect, void *, size_t, int)
GLIBC2(int, mlock, const void *, size_t)
GLIBC2(int, munlock, const void *, size_t)
GLIBC1(int, mlockall, int)
GLIBC3(int, msync, void *, size_t, int)

GLIBC(int, munlockall, (void))
{

	return E(munlockall());
}

GLIBC(int, mincore, (void *p, size_t len, unsigned char *v))
{
	const size_t n = howmany(len, (size_t)getpagesize());
	int r;

	r = E(mincore(p, len, (char *)v));
	for (size_t i = 0; r == 0 && i < n; i++)
		v[i] = v[i] != 0;
	return r;
}

GLIBC(void *, mremap, (void *old, size_t olen, size_t len, int flags, ...))
{
	va_list ap;
	void *new, *p;

	va_start(ap, flags);
	new = va_arg(ap, void *);
	va_end(ap);

	if ((flags & ~3) != 0 || (flags & 3) == 2) {
		(void)FAIL(EINVAL);
		return MAP_FAILED;
	}
	if (flags & 2)
		return E(mremap(old, olen, new, len, MAP_FIXED));
	/* Both leave it where it is if they can. */
	p = E(mremap(old, olen, old, len, MAP_FIXED));
	if (p != MAP_FAILED)
		return p;
	if (flags & 1)
		return E(mremap(old, olen, NULL, len, 0));
	(void)FAIL(ENOMEM);
	return MAP_FAILED;
}

GLIBC(int, madvise, (void *p, size_t len, int advice))
{

	switch (advice) {
	case 0:
		return E(madvise(p, len, MADV_NORMAL));
	case 1:
		return E(madvise(p, len, MADV_RANDOM));
	case 2:
		return E(madvise(p, len, MADV_SEQUENTIAL));
	case 3:
		return E(madvise(p, len, MADV_WILLNEED));
	case 4:			/* no hint there, it is zero afterwards */
		return E(madvise(p, len, MADV_DISCARD));
	case 8:
		return E(madvise(p, len, MADV_FREE));
	case 10:		/* MADV_DONTFORK */
		return E(minherit(p, len, MAP_INHERIT_NONE));
	case 11:		/* MADV_DOFORK */
	case 19:		/* MADV_KEEPONFORK */
		return E(minherit(p, len, MAP_INHERIT_COPY));
	case 18:		/* MADV_WIPEONFORK */
		return E(minherit(p, len, MAP_INHERIT_ZERO));
	case 14:
		return E(madvise(p, len, MADV_HUGEPAGE));
	case 15:
		return E(madvise(p, len, MADV_NOHUGEPAGE));
	case 12:		/* MADV_MERGEABLE, UNMERGEABLE */
	case 13:
	case 16:		/* MADV_DONTDUMP, DODUMP */
	case 17:
		return 0;
	default:
		return FAIL(EINVAL);
	}
}

GLIBC(int, posix_madvise, (void *p, size_t len, int advice))
{

	/* The values are the same. */
	return gl_from_errno(posix_madvise(p, len, advice));
}

GLIBC(int, shm_open, (const char *name, int flags, mode_t m))
{

	return E(shm_open(name, gl_to_oflags(flags), m));
}

GLIBC1(int, shm_unlink, const char *)
GLIBC2(int, memfd_create, const char *, unsigned int)
/* A key has 32 bits there, and 64 here. */
GLIBC(int, shmget, (int32_t key, size_t size, int flags))
{

	return E(shmget(key, size, flags));
}

GLIBC3(void *, shmat, int, const void *, int)
GLIBC1(int, shmdt, const void *)
GLIBC2(key_t, ftok, const char *, int)

struct lshmid_ds {
	int32_t		key;
	uid_t		uid;
	gid_t		gid;
	uid_t		cuid;
	gid_t		cgid;
	uint32_t	mode;
	uint16_t	pad1, seq;
	uint64_t	spare1[2];
	uint64_t	segsz;
	int64_t		atime, dtime, ctime;
	pid_t		cpid, lpid;
	uint64_t	nattch;
	uint64_t	spare2[2];
};

GLIBC(int, shmctl, (int id, int cmd, struct lshmid_ds *l))
{
	struct shmid_ds s;
	int r;

	switch (cmd) {
	case 0:
		return E(shmctl(id, IPC_RMID, NULL));
	case 1:
		memset(&s, 0, sizeof(s));
		s.shm_perm.uid = l->uid;
		s.shm_perm.gid = l->gid;
		s.shm_perm.mode = (mode_t)l->mode;
		return E(shmctl(id, IPC_SET, &s));
	case 2:
		if ((r = E(shmctl(id, IPC_STAT, &s))) == -1)
			return -1;
		memset(l, 0, sizeof(*l));
		l->key = (int32_t)s.shm_perm._key;
		l->uid = s.shm_perm.uid;
		l->gid = s.shm_perm.gid;
		l->cuid = s.shm_perm.cuid;
		l->cgid = s.shm_perm.cgid;
		l->mode = s.shm_perm.mode;
		l->seq = s.shm_perm._seq;
		l->segsz = s.shm_segsz;
		l->atime = s.shm_atime;
		l->dtime = s.shm_dtime;
		l->ctime = s.shm_ctime;
		l->cpid = s.shm_cpid;
		l->lpid = s.shm_lpid;
		l->nattch = s.shm_nattch;
		return r;
	case 11:
		return E(shmctl(id, SHM_LOCK, NULL));
	case 12:
		return E(shmctl(id, SHM_UNLOCK, NULL));
	default:
		return FAIL(EINVAL);
	}
}

/* These have only to do with the structure. */
#define	L_CBAUD	0x100f

GLIBC(uint32_t, cfgetospeed, (const struct ltermios *l))
{

	return l->c_cflag & L_CBAUD;
}
GLIBC_ALIAS(cfgetispeed, cfgetospeed);

GLIBC(int, cfsetospeed, (struct ltermios *l, uint32_t speed))
{

	if ((speed & ~(uint32_t)L_CBAUD) != 0)
		return FAIL(EINVAL);
	l->c_cflag = (l->c_cflag & ~(uint32_t)L_CBAUD) | speed;
	l->c_ispeed = l->c_ospeed = speed;
	return 0;
}
GLIBC_ALIAS(cfsetspeed, cfsetospeed);

GLIBC(int, cfsetispeed, (struct ltermios *l, uint32_t speed))
{

	/* 0 is the same as for output. */
	return speed == 0 ? 0 : gl_cfsetospeed(l, speed);
}

GLIBC(void, cfmakeraw, (struct ltermios *l))
{

	/* IGNBRK to ICRNL but INPCK and IGNPAR, and IXON. */
	l->c_iflag &= ~0x05ebU;
	l->c_oflag &= ~0x0001U;		/* OPOST */
	/* ISIG, ICANON, ECHO, ECHONL, IEXTEN */
	l->c_lflag &= ~0x804bU;
	l->c_cflag = (l->c_cflag & ~0x0130U) | 0x0030;	/* CS8 */
	l->c_cc[6] = 1;			/* VMIN */
	l->c_cc[5] = 0;			/* VTIME */
}

/* Pseudo-terminals. */
GLIBC(int, posix_openpt, (int flags))
{

	return E(posix_openpt(gl_to_oflags(flags)));
}
GLIBC1(int, grantpt, int)
GLIBC1(int, unlockpt, int)
GLIBC1(char *, ptsname, int)

GLIBC(int, ptsname_r, (int fd, char *buf, size_t len))
{

	return gl_from_errno(ptsname_r(fd, buf, len));
}
