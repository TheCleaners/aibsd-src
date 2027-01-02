/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * The tree of nodes behind sysfs.  See sysfs.h.
 *
 * One mutex guards the shape of the tree, the reference counts and the
 * counts of running calls; no call is made with it held.
 *
 * References keep a node's memory, nothing else: the tree has one while
 * the node is in it, each child has one on its parent and each link on
 * its target, and vnodes have one.  What a node's functions use is kept
 * by the owner until sysfs_node_remove returns, so a call is made only
 * between sysfs_node_enter, which fails for a removed node, and
 * sysfs_node_exit, and removal waits for the count between them to drop
 * to zero.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/condvar.h>
#include <sys/dirent.h>
#include <sys/errno.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/once.h>
#include <sys/pool.h>
#include <sys/stat.h>
#include <sys/systm.h>

#include <fs/sysfs/sysfs.h>

#ifdef SYSFS_TEST
/* The test's broken variant, which its race check must catch.  */
extern bool sysfs_test_nodrain;
#define	SYSFS_NODRAIN	sysfs_test_nodrain
#else
#define	SYSFS_NODRAIN	false
#endif

kmutex_t sysfs_lock;
static kcondvar_t sysfs_cv;		/* a removed node's calls are over */
static pool_cache_t sysfs_page_cache;
static struct sysfs_node *sysfs_root_node;
static uint64_t sysfs_next_id;
static ONCE_DECL(sysfs_once);

/* Directories that are there from the start, as programs expect.  */
static const char *const sysfs_top[] = {
	"bus", "class", "dev", "devices", "kernel", "module",
};

static struct sysfs_node *
sysfs_node_alloc(const char *name, enum vtype type, mode_t mode)
{
	struct sysfs_node *sn;

	sn = kmem_zalloc(sizeof(*sn), KM_SLEEP);
	sn->sn_name = kmem_strdup(name, KM_SLEEP);
	sn->sn_namelen = strlen(name);
	sn->sn_type = type;
	sn->sn_mode = mode & ALLPERMS;
	getnanotime(&sn->sn_time);
	sn->sn_refs = 1;
	TAILQ_INIT(&sn->sn_children);
	TAILQ_INIT(&sn->sn_snaps);
	return sn;
}

static int
sysfs_tree_init(void)
{
	struct sysfs_node *root;
	unsigned i;

	mutex_init(&sysfs_lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&sysfs_cv, "sysfsgo");
	sysfs_page_cache = pool_cache_init(PAGE_SIZE, PAGE_SIZE, 0, 0,
	    "sysfspg", NULL, IPL_NONE, NULL, NULL, NULL);

	root = sysfs_node_alloc("", VDIR, 0555);
	root->sn_id = SYSFS_ID_FIRST;
	sysfs_next_id = SYSFS_ID_FIRST + 1;
	sysfs_root_node = root;
	for (i = 0; i < __arraycount(sysfs_top); i++) {
		struct sysfs_node *sn;

		/* Not by way of sysfs_node_root, which waits for us.  */
		sn = sysfs_node_alloc(sysfs_top[i], VDIR, 0555);
		sn->sn_id = sysfs_next_id++;
		sn->sn_parent = root;
		root->sn_refs++;
		root->sn_nsubdirs++;
		TAILQ_INSERT_TAIL(&root->sn_children, sn, sn_entry);
	}
	return 0;
}

struct sysfs_node *
sysfs_node_root(void)
{

	RUN_ONCE(&sysfs_once, sysfs_tree_init);
	return sysfs_root_node;
}

/* The file system module goes: nobody uses the tree any more.  */
void
sysfs_tree_fini(void)
{
	struct sysfs_node *root = sysfs_node_root();
	struct sysfs_node *sn;

	TAILQ_FOREACH(sn, &root->sn_children, sn_entry)
		KASSERTMSG(TAILQ_EMPTY(&sn->sn_children),
		    "/%s is not empty", sn->sn_name);
	sysfs_node_remove(root);
	KASSERTMSG(root->sn_refs == 1, "%u references", root->sn_refs);
	sysfs_node_rele(root);
	pool_cache_destroy(sysfs_page_cache);
	cv_destroy(&sysfs_cv);
	mutex_destroy(&sysfs_lock);
}

char *
sysfs_page_get(void)
{
	char *page;

	page = pool_cache_get(sysfs_page_cache, PR_WAITOK);
	KASSERT(((uintptr_t)page & PAGE_MASK) == 0);
	memset(page, 0, PAGE_SIZE);
	return page;
}

void
sysfs_page_put(char *page)
{

	pool_cache_put(sysfs_page_cache, page);
}

void
sysfs_node_hold(struct sysfs_node *sn)
{

	mutex_enter(&sysfs_lock);
	KASSERT(sn->sn_refs > 0);
	sn->sn_refs++;
	mutex_exit(&sysfs_lock);
}

/*
 * Drop a reference with sysfs_lock held.  A node without any goes on
 * the list at *freep, to be freed without the lock, and so do the
 * parent and the target if it held the last reference to them.
 */
static void
sysfs_node_rele_locked(struct sysfs_node *sn, struct sysfs_node **freep)
{
	struct sysfs_node *next, *todo = NULL;

	KASSERT(mutex_owned(&sysfs_lock));
	/*
	 * Nodes to look at are chained by sn_arg0, which a dying node
	 * does not need: chains of parents can be long.
	 */
	for (;;) {
		KASSERT(sn->sn_refs > 0);
		if (--sn->sn_refs == 0) {
			KASSERT(sn->sn_active == 0);
			KASSERT(TAILQ_EMPTY(&sn->sn_children));
			sn->sn_arg0 = todo;
			todo = sn;
		}
		/* Next: what the node on top of the chain refers to.  */
		for (;;) {
			if (todo == NULL)
				return;
			if ((next = todo->sn_target) != NULL) {
				todo->sn_target = NULL;
				break;
			}
			if ((next = todo->sn_parent) != NULL) {
				todo->sn_parent = NULL;
				break;
			}
			next = todo->sn_arg0;
			todo->sn_arg0 = *freep;
			*freep = todo;
			todo = next;
		}
		sn = next;
	}
}

static void
sysfs_node_free_list(struct sysfs_node *sn)
{
	struct sysfs_node *next;
	struct sysfs_snapshot *ss;

	for (; sn != NULL; sn = next) {
		next = sn->sn_arg0;
		while ((ss = TAILQ_FIRST(&sn->sn_snaps)) != NULL) {
			TAILQ_REMOVE(&sn->sn_snaps, ss, ss_entry);
			kmem_free(ss, sizeof(*ss) + ss->ss_len);
		}
		kmem_strfree(sn->sn_name);
		kmem_free(sn, sizeof(*sn));
	}
}

void
sysfs_node_rele(struct sysfs_node *sn)
{
	struct sysfs_node *gone = NULL;

	mutex_enter(&sysfs_lock);
	sysfs_node_rele_locked(sn, &gone);
	mutex_exit(&sysfs_lock);
	sysfs_node_free_list(gone);
}

/* The child of that name, not referenced, or NULL.  */
struct sysfs_node *
sysfs_node_find(struct sysfs_node *dir, const char *name, size_t namelen)
{
	struct sysfs_node *sn;

	KASSERT(mutex_owned(&sysfs_lock));
	TAILQ_FOREACH(sn, &dir->sn_children, sn_entry) {
		if (sn->sn_namelen == namelen &&
		    memcmp(sn->sn_name, name, namelen) == 0)
			return sn;
	}
	return NULL;
}

struct sysfs_node *
sysfs_node_lookup(struct sysfs_node *dir, const char *name)
{
	struct sysfs_node *sn;

	mutex_enter(&sysfs_lock);
	if ((sn = sysfs_node_find(dir, name, strlen(name))) != NULL)
		sn->sn_refs++;
	mutex_exit(&sysfs_lock);
	return sn;
}

struct sysfs_node *
sysfs_node_parent(struct sysfs_node *sn)
{
	struct sysfs_node *parent = sn->sn_parent;

	if (parent != NULL)
		sysfs_node_hold(parent);
	return parent;
}

struct sysfs_node *
sysfs_node_target(struct sysfs_node *sn)
{

	if (sn->sn_type != VLNK)
		return NULL;
	sysfs_node_hold(sn->sn_target);
	return sn->sn_target;
}

static int
sysfs_node_checkname(const char *name)
{

	if (name == NULL || *name == '\0' || strchr(name, '/') != NULL ||
	    strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
		return EINVAL;
	if (strlen(name) > MAXNAMLEN)
		return ENAMETOOLONG;
	return 0;
}

/*
 * Put a new node, with its one reference, into dir.  If the name is
 * taken and existing is not NULL, return that node there, referenced.
 */
static int
sysfs_node_add(struct sysfs_node *dir, struct sysfs_node *sn,
    struct sysfs_node **nodep, struct sysfs_node **existing)
{
	struct sysfs_node *other, *gone = NULL;
	int error = 0;

	KASSERT(dir->sn_type == VDIR);
	mutex_enter(&sysfs_lock);
	if (dir->sn_dead) {
		error = ENOENT;
	} else if ((other = sysfs_node_find(dir, sn->sn_name,
		    sn->sn_namelen)) != NULL) {
		error = EEXIST;
		if (existing != NULL) {
			other->sn_refs++;
			*existing = other;
		}
	} else {
		sn->sn_id = sysfs_next_id++;
		sn->sn_parent = dir;
		dir->sn_refs++;
		if (sn->sn_type == VDIR)
			dir->sn_nsubdirs++;
		TAILQ_INSERT_TAIL(&dir->sn_children, sn, sn_entry);
		if (nodep != NULL) {
			sn->sn_refs++;
			*nodep = sn;
		}
	}
	if (error)
		sysfs_node_rele_locked(sn, &gone);
	mutex_exit(&sysfs_lock);
	sysfs_node_free_list(gone);
	return error;
}

int
sysfs_node_dir(struct sysfs_node *dir, const char *name,
    struct sysfs_node **nodep)
{
	int error;

	if ((error = sysfs_node_checkname(name)) != 0)
		return error;
	return sysfs_node_add(dir, sysfs_node_alloc(name, VDIR, 0555), nodep,
	    NULL);
}

int
sysfs_node_subdir(struct sysfs_node *dir, const char *name,
    struct sysfs_node **nodep)
{
	struct sysfs_node *sn = NULL;
	int error;

	if ((error = sysfs_node_checkname(name)) != 0)
		return error;
	error = sysfs_node_add(dir, sysfs_node_alloc(name, VDIR, 0555),
	    &sn, &sn);
	if (error == EEXIST && sn->sn_type == VDIR)
		error = 0;
	if (sn != NULL && (error != 0 || nodep == NULL))
		sysfs_node_rele(sn);
	else if (error == 0)
		*nodep = sn;
	return error;
}

int
sysfs_node_file(struct sysfs_node *dir, const char *name, mode_t mode,
    size_t size, const struct sysfs_file_ops *ops, void *arg0, void *arg1,
    struct sysfs_node **nodep)
{
	struct sysfs_node *sn;
	int error;

	if ((error = sysfs_node_checkname(name)) != 0)
		return error;
	sn = sysfs_node_alloc(name, VREG, mode);
	sn->sn_size = size;
	sn->sn_ops = ops;
	sn->sn_arg0 = arg0;
	sn->sn_arg1 = arg1;
	return sysfs_node_add(dir, sn, nodep, NULL);
}

int
sysfs_node_link(struct sysfs_node *dir, const char *name,
    struct sysfs_node *target, struct sysfs_node **nodep)
{
	struct sysfs_node *sn;
	int error;

	if ((error = sysfs_node_checkname(name)) != 0)
		return error;
	sn = sysfs_node_alloc(name, VLNK, 0777);
	sysfs_node_hold(target);
	sn->sn_target = target;
	return sysfs_node_add(dir, sn, nodep, NULL);
}

/*
 * Begin and end a call of a node's functions.
 */
int
sysfs_node_enter(struct sysfs_node *sn)
{
	int error = 0;

	mutex_enter(&sysfs_lock);
	if (sn->sn_dead)
		error = ENODEV;
	else
		sn->sn_active++;
	mutex_exit(&sysfs_lock);
	return error;
}

void
sysfs_node_exit(struct sysfs_node *sn)
{

	mutex_enter(&sysfs_lock);
	KASSERT(sn->sn_active > 0);
	if (--sn->sn_active == 0 && sn->sn_dead)
		cv_broadcast(&sysfs_cv);
	mutex_exit(&sysfs_lock);
}

/* The node after sn in a walk of top's tree, parents first.  */
static struct sysfs_node *
sysfs_node_next(struct sysfs_node *top, struct sysfs_node *sn)
{
	struct sysfs_node *next;

	if ((next = TAILQ_FIRST(&sn->sn_children)) != NULL)
		return next;
	for (; sn != top; sn = sn->sn_parent) {
		if ((next = TAILQ_NEXT(sn, sn_entry)) != NULL)
			return next;
	}
	return NULL;
}

/*
 * Remove top and everything below it from the tree, and wait until no
 * function of theirs runs.  The caller must have a reference to top, or
 * be the only one who removes it; it keeps the reference.  Removing a
 * node that is removed already, on its own or with a parent, only waits.
 * What somebody else is removing from below top at the same time is for
 * them to wait for.
 */
void
sysfs_node_remove(struct sysfs_node *top)
{
	struct sysfs_node *sn, *parent, *gone = NULL;

	mutex_enter(&sysfs_lock);
	KASSERT(top->sn_refs > 0);
	top->sn_refs++;
	if (!top->sn_dead) {
		/* From here on nobody adds to it or enters it.  */
		for (sn = top; sn != NULL; sn = sysfs_node_next(top, sn))
			sn->sn_dead = true;
		/* Nor finds it.  The tree's reference goes at the end.  */
		if ((parent = top->sn_parent) != NULL) {
			TAILQ_REMOVE(&parent->sn_children, top, sn_entry);
			if (top->sn_type == VDIR)
				parent->sn_nsubdirs--;
			top->sn_refs--;
			KASSERT(top->sn_refs > 0);
		}
	}

	/*
	 * Somebody else may be removing a part or the whole of this and
	 * take it apart while we sleep, so begin again each time.
	 */
again:
	for (sn = top; sn != NULL; sn = sysfs_node_next(top, sn)) {
		KASSERT(sn->sn_dead);
		if (sn->sn_active > 0 && !SYSFS_NODRAIN) {
			cv_wait(&sysfs_cv, &sysfs_lock);
			goto again;
		}
	}

	/* Take it apart: always the last leaf.  */
	for (;;) {
		for (sn = top; !TAILQ_EMPTY(&sn->sn_children);)
			sn = TAILQ_FIRST(&sn->sn_children);
		if (sn == top)
			break;
		TAILQ_REMOVE(&sn->sn_parent->sn_children, sn, sn_entry);
		sysfs_node_rele_locked(sn, &gone);
	}
	sysfs_node_rele_locked(top, &gone);
	mutex_exit(&sysfs_lock);
	sysfs_node_free_list(gone);
}

/*
 * Remove all that is in dir but what keep() wants to stay, each entry as
 * sysfs_node_remove does.  For an owner of a directory that others add
 * to.  keep() is called with sysfs_lock held.  Entries added while this
 * runs may stay: whoever adds them must be done.
 */
void
sysfs_node_prune(struct sysfs_node *dir,
    bool (*keep)(void *, struct sysfs_node *), void *cookie)
{
	struct sysfs_node *sn;

	KASSERT(dir->sn_type == VDIR);
	for (;;) {
		mutex_enter(&sysfs_lock);
		if (dir->sn_dead) {
			mutex_exit(&sysfs_lock);
			/* Removed with all in it: wait for that.  */
			sysfs_node_remove(dir);
			return;
		}
		TAILQ_FOREACH(sn, &dir->sn_children, sn_entry) {
			if (!(*keep)(cookie, sn))
				break;
		}
		if (sn != NULL)
			sn->sn_refs++;
		mutex_exit(&sysfs_lock);
		if (sn == NULL)
			return;
		sysfs_node_remove(sn);
		sysfs_node_rele(sn);
	}
}

/*
 * The text of a link: from its directory up to the closest one it has
 * in common with its target, and down.  ENOENT if either was removed.
 */
int
sysfs_node_linkpath(struct sysfs_node *sn, char *buf, size_t size)
{
	struct sysfs_node *a, *b, *t;
	unsigned da, db, up;
	size_t len, pos;
	int error = 0;

	mutex_enter(&sysfs_lock);
	if (sn->sn_dead || sn->sn_target->sn_dead) {
		error = ENOENT;
		goto out;
	}
	for (da = 0, a = sn->sn_parent; a->sn_parent != NULL; a = a->sn_parent)
		da++;
	for (db = 0, b = sn->sn_target; b->sn_parent != NULL; b = b->sn_parent)
		db++;
	a = sn->sn_parent;
	b = sn->sn_target;
	up = 0;
	len = 0;
	while (a != b) {
		if (da >= db) {
			a = a->sn_parent;
			da--;
			up++;
		} else {
			len += b->sn_namelen + 1;
			b = b->sn_parent;
			db--;
		}
	}
	/* Now a is what they have in common.  */
	len += 3 * up;
	if (len == 0)
		len = 2;		/* "." */
	if (len > size) {
		error = ENAMETOOLONG;
		goto out;
	}
	/* Each part ends in a '/', the last in the NUL.  */
	buf[0] = '.';
	for (pos = 0; pos < 3 * up; pos += 3)
		memcpy(buf + pos, "../", 3);
	pos = len;
	for (t = sn->sn_target; t != a; t = t->sn_parent) {
		pos -= t->sn_namelen + 1;
		memcpy(buf + pos, t->sn_name, t->sn_namelen);
		buf[pos + t->sn_namelen] = '/';
	}
	buf[len - 1] = '\0';
out:	mutex_exit(&sysfs_lock);
	return error;
}
