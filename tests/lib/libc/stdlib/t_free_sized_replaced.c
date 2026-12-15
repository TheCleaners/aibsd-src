/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A program that replaces malloc and free but not free_sized: libc's
 * free_sized must hand the block to the program's free.  Giving it to
 * libc's allocator instead would free memory that allocator never
 * owned.  Also built statically (t_free_sized_replaced_static): such a
 * program must link and fork without libc's allocator coming along.
 */

#include <sys/mman.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define	ARENA_SIZE	(64u << 20)
#define	MAGIC		0x5afec0deu

struct hdr {
	size_t		size;
	uint32_t	magic;
	uint32_t	pad;
	uint64_t	align;		/* keeps the payload 16-aligned */
};

static char *arena, *next;
static unsigned long frees, bad_frees;

static void *
arena_alloc(size_t align, size_t size)
{
	uintptr_t p;
	struct hdr *h;

	if (arena == NULL) {
		arena = mmap(NULL, ARENA_SIZE, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		if (arena == MAP_FAILED)
			abort();
		next = arena;
	}
	if (align < 16)
		align = 16;
	p = ((uintptr_t)next + sizeof(*h) + align - 1) & ~(uintptr_t)(align - 1);
	if (p + size > (uintptr_t)arena + ARENA_SIZE) {
		errno = ENOMEM;
		return NULL;
	}
	h = (struct hdr *)p - 1;
	h->size = size;
	h->magic = MAGIC;
	next = (char *)(p + size);
	return (void *)p;
}

void *
malloc(size_t size)
{
	return arena_alloc(16, size);
}

void *
calloc(size_t n, size_t size)
{
	void *p;

	if (size != 0 && n > SIZE_MAX / size) {
		errno = ENOMEM;
		return NULL;
	}
	p = arena_alloc(16, n * size);
	if (p != NULL)
		memset(p, 0, n * size);
	return p;
}

void
free(void *p)
{
	struct hdr *h;

	if (p == NULL) {
		frees++;
		return;
	}
	h = (struct hdr *)p - 1;
	if ((char *)p < arena || (char *)p >= arena + ARENA_SIZE ||
	    h->magic != MAGIC)
		bad_frees++;
	else
		h->magic = 0;
	frees++;
}

void *
realloc(void *p, size_t size)
{
	void *q;

	if (p == NULL)
		return malloc(size);
	q = malloc(size);
	if (q != NULL) {
		size_t old = ((struct hdr *)p - 1)->size;

		memcpy(q, p, old < size ? old : size);
		free(p);
	}
	return q;
}

void *
aligned_alloc(size_t align, size_t size)
{
	return arena_alloc(align, size);
}

int
posix_memalign(void **pp, size_t align, size_t size)
{
	void *p = arena_alloc(align, size);

	if (p == NULL)
		return ENOMEM;
	*pp = p;
	return 0;
}

ATF_TC_WITHOUT_HEAD(reaches_program_free);
ATF_TC_BODY(reaches_program_free, tc)
{
	unsigned long before;
	void *p;

	p = malloc(100);
	ATF_REQUIRE(p != NULL);
	before = frees;
	free_sized(p, 100);
	ATF_CHECK_EQ(frees, before + 1);
	ATF_CHECK_EQ(bad_frees, 0);

	p = aligned_alloc(64, 128);
	ATF_REQUIRE(p != NULL);
	before = frees;
	free_aligned_sized(p, 64, 128);
	ATF_CHECK_EQ(frees, before + 1);
	ATF_CHECK_EQ(bad_frees, 0);

	before = frees;
	free_sized(NULL, 8);
	ATF_CHECK_EQ(frees, before + 1);	/* free(NULL) is a call too */
}

ATF_TC_WITHOUT_HEAD(fork);
ATF_TC_BODY(fork, tc)
{
	unsigned long before;
	pid_t pid;
	int status;

	/* fork() must not need libc's allocator; the child uses ours */
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		before = frees;
		free_sized(malloc(100), 100);
		_exit(frees == before + 1 && bad_frees == 0 ? 0 : 1);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, reaches_program_free);
	ATF_TP_ADD_TC(tp, fork);

	return atf_no_error();
}
