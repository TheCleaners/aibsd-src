/* SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause) */
/*
 * aiBSD: what libbpf's BTF code needs from the rest of libbpf.
 *
 * libbpf_set_print(), libbpf_print() and libbpf_get_error() follow
 * libbpf v1.7.0's src/libbpf.c (used under BSD-2-Clause).  There is
 * no kernel BPF: loading BTF into a kernel fails with ENOSYS, and
 * split-BTF relocation (btf__relocate) is not provided.
 */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "libbpf.h"
#include "bpf.h"
#include "btf.h"
#include "libbpf_internal.h"

static int
base_pr(enum libbpf_print_level level, const char *format, va_list args)
{
	static enum libbpf_print_level min_level = LIBBPF_INFO;
	static bool initialized;
	const char *v;

	if (!initialized) {
		initialized = true;
		if ((v = getenv("LIBBPF_LOG_LEVEL")) != NULL) {
			if (strcasecmp(v, "warn") == 0)
				min_level = LIBBPF_WARN;
			else if (strcasecmp(v, "debug") == 0)
				min_level = LIBBPF_DEBUG;
			else if (strcasecmp(v, "info") == 0)
				min_level = LIBBPF_INFO;
		}
	}
	if (level > min_level)
		return 0;
	return vfprintf(stderr, format, args);
}

static libbpf_print_fn_t libbpf_pr = base_pr;

libbpf_print_fn_t
libbpf_set_print(libbpf_print_fn_t fn)
{

	return __atomic_exchange_n(&libbpf_pr, fn, __ATOMIC_RELAXED);
}

void
libbpf_print(enum libbpf_print_level level, const char *format, ...)
{
	libbpf_print_fn_t fn = __atomic_load_n(&libbpf_pr, __ATOMIC_RELAXED);
	va_list args;
	int old_errno;

	if (fn == NULL)
		return;
	old_errno = errno;
	va_start(args, format);
	fn(level, format, args);
	va_end(args);
	errno = old_errno;
}

long
libbpf_get_error(const void *ptr)
{

	if (!IS_ERR_OR_NULL(ptr))
		return 0;
	if (IS_ERR(ptr))
		errno = -PTR_ERR(ptr);
	return -errno;
}

int
bpf_btf_load(const void *data, size_t size, struct bpf_btf_load_opts *opts)
{

	(void)data; (void)size; (void)opts;
	errno = ENOSYS;
	return -ENOSYS;
}

int
bpf_btf_get_fd_by_id(__u32 id)
{

	(void)id;
	errno = ENOSYS;
	return -ENOSYS;
}

int
bpf_btf_get_fd_by_id_opts(__u32 id, const struct bpf_get_fd_by_id_opts *opts)
{

	(void)id; (void)opts;
	errno = ENOSYS;
	return -ENOSYS;
}

int
bpf_btf_get_info_by_fd(int fd, struct bpf_btf_info *info, __u32 *len)
{

	(void)fd; (void)info; (void)len;
	errno = ENOSYS;
	return -ENOSYS;
}

int
btf_relocate(struct btf *btf, const struct btf *base_btf, __u32 **id_map)
{

	(void)btf; (void)base_btf; (void)id_map;
	return -EOPNOTSUPP;
}
