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

#ifndef _FS_SYSFS_SYSFS_H_
#define _FS_SYSFS_SYSFS_H_

/*
 * sysfs: a tree of kernel objects and their attributes, in the layout
 * Linux programs know from /sys, and the read-only file system that
 * shows it.
 *
 * Whoever has something to show adds nodes: directories, links between
 * nodes, and files whose text or bytes come from a function called for
 * each read.  The tree exists whether or not it is mounted, and every
 * mount shows the same one.
 *
 * Removing a node removes everything below it and waits for the
 * functions running for it: when sysfs_node_remove returns, none of them
 * runs or will be called again, so what they use may go away.  Programs
 * that still have such a file open get ENODEV.  A node's functions must
 * therefore not remove the node, and must not wait for a lock held
 * around its removal.
 */

#ifdef _KERNEL

#include <sys/types.h>
#include <sys/queue.h>
#include <sys/time.h>
#include <sys/vnode.h>

struct sysfs_node;

/* What a file does.  arg0 and arg1 are those given to sysfs_node_file. */
struct sysfs_file_ops {
	/*
	 * Text of at most a page, asked for as a whole: buf is a zeroed,
	 * page-aligned page.  Sets *lenp.
	 */
	int	(*sfo_show)(void *arg0, void *arg1, char *buf, size_t *lenp);
	/*
	 * Or bytes at an offset: at most *lenp, which is at most a page,
	 * into the same kind of page.  Sets *lenp; 0 is the end.
	 */
	int	(*sfo_read)(void *arg0, void *arg1, void *buf, off_t off,
		    size_t *lenp);
	/*
	 * To set the attribute.  Nothing calls this: the file system is
	 * read-only.  It is here so that those who have the function
	 * already pass it.
	 */
	int	(*sfo_store)(void *arg0, void *arg1, const char *buf,
		    size_t len);
};

/*
 * All of these may sleep.  A node pointer returned through nodep is
 * referenced: sysfs_node_rele drops it, which does not remove the node.
 * nodep may be NULL.  Errors: EEXIST for a name in use, ENOENT if the
 * parent has been removed, EINVAL or ENAMETOOLONG for a bad name.
 */
struct sysfs_node *
	sysfs_node_root(void);		/* not referenced */
int	sysfs_node_dir(struct sysfs_node *, const char *,
	    struct sysfs_node **);
int	sysfs_node_subdir(struct sysfs_node *, const char *,
	    struct sysfs_node **);	/* the one there, or a new one */
int	sysfs_node_file(struct sysfs_node *, const char *, mode_t, size_t,
	    const struct sysfs_file_ops *, void *, void *,
	    struct sysfs_node **);
int	sysfs_node_link(struct sysfs_node *, const char *,
	    struct sysfs_node *, struct sysfs_node **);
struct sysfs_node *
	sysfs_node_lookup(struct sysfs_node *, const char *);
struct sysfs_node *
	sysfs_node_parent(struct sysfs_node *);	/* referenced */
struct sysfs_node *
	sysfs_node_target(struct sysfs_node *);	/* a link's; referenced */
void	sysfs_node_hold(struct sysfs_node *);
void	sysfs_node_rele(struct sysfs_node *);
void	sysfs_node_remove(struct sysfs_node *);
/* Remove a directory's entries but those the function wants to stay.  */
void	sysfs_node_prune(struct sysfs_node *,
	    bool (*)(void *, struct sysfs_node *), void *);

/*
 * For the file system itself.
 */

/* What a reader got at offset 0, for its reads at later offsets.  */
struct sysfs_snapshot {
	TAILQ_ENTRY(sysfs_snapshot)	ss_entry;
	pid_t				ss_pid;
	lwpid_t				ss_lid;
	size_t				ss_len;
	char				ss_text[];
};

struct sysfs_node {
	/* Constant */
	struct sysfs_node		*sn_parent;	/* referenced; or NULL */
	char				*sn_name;
	size_t				sn_namelen;
	uint64_t			sn_id;		/* unique; file number */
	enum vtype			sn_type;	/* VDIR, VREG, VLNK */
	mode_t				sn_mode;
	size_t				sn_size;	/* 0 if not known */
	struct timespec			sn_time;	/* when added */
	const struct sysfs_file_ops	*sn_ops;	/* VREG */
	void				*sn_arg0, *sn_arg1;
	struct sysfs_node		*sn_target;	/* VLNK; referenced */

	/* Under sysfs_lock */
	unsigned			sn_refs;
	unsigned			sn_active;	/* calls running */
	bool				sn_dead;	/* removed */
	unsigned			sn_nsubdirs;
	unsigned			sn_nsnaps;
	TAILQ_ENTRY(sysfs_node)		sn_entry;	/* in sn_parent's */
	TAILQ_HEAD(, sysfs_node)	sn_children;	/* by sn_id */
	TAILQ_HEAD(, sysfs_snapshot)	sn_snaps;	/* oldest first */
};

#define	VTOSYSFS(vp)	((struct sysfs_node *)(vp)->v_data)

/* File numbers 0 to 2 are not used: readdir's offsets are the numbers. */
#define	SYSFS_ID_FIRST	3

extern kmutex_t sysfs_lock;
extern int (**sysfs_vnodeop_p)(void *);
extern const struct vnodeopv_desc sysfs_vnodeop_opv_desc;

void	sysfs_tree_fini(void);
int	sysfs_node_enter(struct sysfs_node *);
void	sysfs_node_exit(struct sysfs_node *);
struct sysfs_node *
	sysfs_node_find(struct sysfs_node *, const char *, size_t);
int	sysfs_node_linkpath(struct sysfs_node *, char *, size_t);
char	*sysfs_page_get(void);
void	sysfs_page_put(char *);

#endif	/* _KERNEL */

#endif	/* _FS_SYSFS_SYSFS_H_ */
