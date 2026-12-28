/*	$NetBSD: drm_sysctl.c,v 1.8 2021/12/19 11:36:57 riastradh Exp $	*/

/*-
 * Copyright (c) 2014 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Christos Zoulas.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: drm_sysctl.c,v 1.8 2021/12/19 11:36:57 riastradh Exp $");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/kmem.h>
#include <sys/queue.h>
#include <sys/systm.h>
#include <sys/sysctl.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/static_init_netbsd.h>
/* We need to specify the type programmatically */
#undef sysctl_createv

#include <drm/drm_sysctl.h>

#ifdef SYSCTL_INCLUDE_DESCR
static const char *
drm_sysctl_get_description(const struct linux_module_param_info *p,
    const struct drm_sysctl_def *def)
{
	const void * const *b = def->bd, * const *e = def->ed;

	for (; b < e; b++) {
		const struct linux_module_param_desc *d = *b;
		if (*b == linux_link_set_anchor)
			continue;
		if (strcmp(p->dname, d->name) == 0)
			return d->description;
	}
	return NULL;
}
#endif

#ifdef notyet
static uint64_t
drm_sysctl_get_value(const struct linux_module_param_info *p)
{
	switch (p->type) {
	case MTYPE_bool:
		return *(bool *)p->ptr;
	case MTYPE_int:
		return *(int *)p->ptr;
	case MTYPE_uint:
		return *(unsigned *)p->ptr;
	case MTYPE_ulong:
		return *(unsigned long *)p->ptr;
	default:
		aprint_error("unhandled module param type %d for %s\n",
		    p->type, p->name);
		return 0;
	}
}

static size_t
drm_sysctl_get_size(const struct linux_module_param_info *p)
{
	switch (p->type) {
	case MTYPE_bool:
		return sizeof(bool);
	case MTYPE_int:
		return sizeof(int);
	case MTYPE_uint:
		return sizeof(unsigned);
	case MTYPE_ulong:
		return sizeof(unsigned long);
	default:
		aprint_error("unhandled module param type %d for %s\n",
		    p->type, p->name);
		return sizeof(void *);
	}
}
#endif

static int
drm_sysctl_get_type(const struct linux_module_param_info *p)
{
	switch (p->type) {
	case MTYPE_bool:
		return CTLTYPE_BOOL;
	case MTYPE_int:
	case MTYPE_bint:
	case MTYPE_hexint:
		return CTLTYPE_INT;
	case MTYPE_ullong:
		return CTLTYPE_QUAD;
	case MTYPE_charp:
	case MTYPE_string:
	case MTYPE_cb:
		return CTLTYPE_STRING;
	case MTYPE_uint:
		return CTLTYPE_INT; /* XXX */
	case MTYPE_ulong:
		return sizeof(unsigned long) == sizeof(uint64_t) ?
		    CTLTYPE_QUAD : CTLTYPE_INT;
	default:
		aprint_error("unhandled module param type %d for %s\n",
		    p->type, p->name);
		return CTLTYPE_NODE;
	}
}


/*
 * A writable parameter: after a write, tell drmkms (drm_sysctl_changed)
 * so that a setting read only at some point -- video= when outputs are
 * probed -- can take effect at once.
 */
static int
drm_sysctl_handler(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int error;

	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	drm_sysctl_changed(rnode->sysctl_data);
	return 0;
}

/*
 * A parameter with set and get functions of its own (module_param_cb):
 * its text is made on every read, and a write is handed to set.
 */
static int
drm_sysctl_cb_handler(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	const struct linux_module_param_info *p = rnode->sysctl_data;
	const struct kernel_param kp = {
		.name = p->dname,
		.ops = p->ops,
		.perm = p->mode,
		.arg = p->ptr,
	};
	char *buf;
	int len, error;

	buf = kmem_zalloc(PAGE_SIZE, KM_SLEEP);
	len = p->ops->get != NULL ? (*p->ops->get)(buf, &kp) : 0;
	if (len < 0) {
		error = -len;
		goto out;
	}
	len = MIN(len, PAGE_SIZE - 1);
	buf[len] = '\0';
	if (len > 0 && buf[len - 1] == '\n')	/* Linux's sysfs line end */
		buf[len - 1] = '\0';
	node.sysctl_data = buf;
	node.sysctl_size = PAGE_SIZE;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		goto out;
	if (p->ops->set == NULL) {
		error = EPERM;
		goto out;
	}
	buf[PAGE_SIZE - 1] = '\0';
	error = -(*p->ops->set)(buf, &kp);
out:	kmem_free(buf, PAGE_SIZE);
	return error;
}

/*
 * A text parameter (charp) is a pointer to its text.  At first that is the
 * driver's own text or NULL; a text that is set is a copy made here.
 * Drivers follow the pointer without a lock, so copies stay until
 * drm_sysctl_fini, and setting an earlier text again takes its copy.
 * sysctl_lock protects the list.
 */
struct drm_sysctl_text {
	SLIST_ENTRY(drm_sysctl_text)	next;
	const struct linux_module_param_info *p;
	char				*initial;	/* before any copy */
	size_t				size;
	char				text[];
};
static SLIST_HEAD(, drm_sysctl_text) drm_sysctl_texts =
    SLIST_HEAD_INITIALIZER(drm_sysctl_texts);

static void
drm_sysctl_set_text(const struct linux_module_param_info *p, const char *text)
{
	char **ptr = p->ptr, *initial = *ptr;
	const size_t size = offsetof(struct drm_sysctl_text, text) +
	    strlen(text) + 1;
	struct drm_sysctl_text *t;

	SLIST_FOREACH(t, &drm_sysctl_texts, next) {
		if (t->p != p)
			continue;
		if (strcmp(t->text, text) == 0) {
			atomic_store_release(ptr, t->text);
			return;
		}
		initial = t->initial;
	}
	t = kmem_alloc(size, KM_SLEEP);
	t->p = p;
	t->initial = initial;
	t->size = size;
	strcpy(t->text, text);
	SLIST_INSERT_HEAD(&drm_sysctl_texts, t, next);
	atomic_store_release(ptr, t->text);
}

/* Give p its first text back and free the copies.  */
static void
drm_sysctl_free_texts(const struct linux_module_param_info *p)
{
	struct drm_sysctl_text *t, *next;

	SLIST_FOREACH_SAFE(t, &drm_sysctl_texts, next, next) {
		if (t->p != p)
			continue;
		*(char **)p->ptr = t->initial;
		SLIST_REMOVE(&drm_sysctl_texts, t, drm_sysctl_text, next);
		kmem_free(t, t->size);
	}
}

static int
drm_sysctl_text_handler(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	const struct linux_module_param_info *p = rnode->sysctl_data;
	const char *text = *(char **)p->ptr;
	char *buf;
	int error;

	buf = kmem_zalloc(PAGE_SIZE, KM_SLEEP);
	if (text != NULL)
		strlcpy(buf, text, PAGE_SIZE);
	node.sysctl_data = buf;
	node.sysctl_size = PAGE_SIZE;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error == 0 && newp != NULL) {
		buf[PAGE_SIZE - 1] = '\0';
		drm_sysctl_set_text(p, buf);
		drm_sysctl_changed(p->ptr);
	}
	kmem_free(buf, PAGE_SIZE);
	return error;
}

static int
drm_sysctl_node(const char *name, const struct sysctlnode **node,
    struct sysctllog **log)
{
	return sysctl_createv(log, 0, node, node,
	    CTLFLAG_PERMANENT, CTLTYPE_NODE, name, NULL,
	    NULL, 0, NULL, 0, CTL_CREATE, CTL_EOL);
}

/*
 * Where a parameter goes: drmkms's own (and its helper modules') keep
 * their historical names directly under hw.drm2, the C variable's name;
 * a driver's go under hw.drm2.<module>, by Linux's parameter name, as
 * users know them (amdgpu.dc is hw.drm2.amdgpu.dc).  Built in or
 * loaded, the names are the same.
 */
static const char *
drm_sysctl_module(const struct linux_module_param_info *p)
{

	if (p->modname == NULL || strncmp(p->modname, "drmkms", 6) == 0)
		return NULL;
	return p->modname;
}

/*
 * A name too long for a sysctl node goes below a node with its beginning:
 * uvm_perf_access_counter_migration_enable is in
 * uvm_perf_access_counter_migration.enable.  The cut is at the last '_'
 * that leaves a beginning that fits, so that names which begin alike end up
 * together, but not before a digit, with which no node's name begins.  *namep becomes what goes in *node.  Loading a module still
 * takes the whole name.
 */
static int
drm_sysctl_long_name(char **namep, const struct sysctlnode **node,
    struct sysctllog **log)
{
	char *name = *namep, *p;
	int error;

	while (strlen(name) >= SYSCTL_NAMELEN) {
		for (p = &name[SYSCTL_NAMELEN - 1]; p > name; p--) {
			if (*p == '_' && p[1] != '\0' && !isdigit(p[1]))
				break;
		}
		if (p == name)
			return ENAMETOOLONG;
		*p++ = '\0';
		if ((error = drm_sysctl_node(name, node, log)) != 0)
			return error;
		name = p;
	}
	*namep = name;
	return 0;
}

void
drm_sysctl_init(struct drm_sysctl_def *def)
{
	const void * const *b = def->bp, * const *e = def->ep;
	const struct sysctlnode *rnode = NULL, *cnode;
	const char *name = "drm2";

	int error;
	if ((error = sysctl_createv(&def->log, 0, NULL, &rnode,
	    CTLFLAG_PERMANENT, CTLTYPE_NODE, name,
	    SYSCTL_DESCR("DRM driver parameters"),
	    NULL, 0, NULL, 0, CTL_HW, CTL_CREATE, CTL_EOL)) != 0) {
		aprint_error("sysctl_createv returned %d, "
		    "for %s ignoring\n", error, name);
		return;
	}

	for (; b < e; b++) {
		const struct linux_module_param_info *p = *b;
		const char *mod;
		if (*b == linux_link_set_anchor)
			continue;
		mod = drm_sysctl_module(p);
		char copy[256], *n, *nn;
		strlcpy(copy, mod != NULL ? p->dname : p->name, sizeof(copy));
		cnode = rnode;
		if (mod != NULL &&
		    (error = drm_sysctl_node(mod, &cnode, &def->log)) != 0) {
			aprint_error("sysctl_createv returned %d, "
			    "for %s ignoring\n", error, mod);
			continue;
		}
		for (n = copy; (nn = strchr(n, '.')) != NULL; n = nn) {
			*nn++ = '\0';
			if ((error = drm_sysctl_node(n, &cnode, &def->log))
			    != 0) {
				aprint_error("sysctl_createv returned %d, "
				    "for %s ignoring\n", error, n);
				continue;
			}
		}
		if ((error = drm_sysctl_long_name(&n, &cnode, &def->log))
		    != 0) {
			aprint_error("%s: no sysctl for it: error %d\n",
			    p->dname, error);
			continue;
		}
	        if ((error = sysctl_createv(&def->log, 0, &cnode,
		    &cnode, (p->mode & 0200) ? CTLFLAG_READWRITE : 0,
		    drm_sysctl_get_type(p), n,
		    SYSCTL_DESCR(drm_sysctl_get_description(p, def)),
		    p->type == MTYPE_cb ? drm_sysctl_cb_handler :
		    p->type == MTYPE_charp ? drm_sysctl_text_handler :
		    (p->mode & 0200) ? drm_sysctl_handler : NULL, 0,
		    p->type == MTYPE_cb || p->type == MTYPE_charp ?
		    __UNCONST(p) : p->ptr,
		    p->type == MTYPE_string ? p->size :
		    p->type == MTYPE_cb || p->type == MTYPE_charp ?
		    PAGE_SIZE : 0,
		    CTL_CREATE, CTL_EOL)) != 0)
			aprint_error("sysctl_createv returned %d, "
			    "for %s ignoring\n", error, n);
	}
}

/*
 * Parse a property's value as a bool: a boolean property ("load drmkms
 * key"), or a string such as 1/0, yes/no, true/false, on/off.
 */
static bool
drm_sysctl_prop_bool(prop_object_t o, bool *v)
{
	const char *s;

	if (prop_object_type(o) == PROP_TYPE_BOOL) {
		*v = prop_bool_true(o);
		return true;
	}
	if (prop_object_type(o) == PROP_TYPE_NUMBER) {
		*v = prop_number_signed_value(o) != 0;
		return true;
	}
	if (prop_object_type(o) != PROP_TYPE_STRING)
		return false;
	s = prop_string_value(o);
	if (!strcmp(s, "1") || !strcasecmp(s, "yes") ||
	    !strcasecmp(s, "true") || !strcasecmp(s, "on")) {
		*v = true;
		return true;
	}
	if (!strcmp(s, "0") || !strcasecmp(s, "no") ||
	    !strcasecmp(s, "false") || !strcasecmp(s, "off")) {
		*v = false;
		return true;
	}
	return false;
}

/* ... and as an integer: a number, or a string in C syntax.  */
static bool
drm_sysctl_prop_int(prop_object_t o, long long *v)
{
	const char *s;
	char *end;
	bool b;

	if (prop_object_type(o) == PROP_TYPE_NUMBER) {
		*v = prop_number_signed_value(o);
		return true;
	}
	if (prop_object_type(o) == PROP_TYPE_STRING) {
		s = prop_string_value(o);
		*v = strtoll(s, &end, 0);
		return *s != '\0' && *end == '\0';
	}
	if (drm_sysctl_prop_bool(o, &b)) {
		*v = b;
		return true;
	}
	return false;
}

static int
drm_sysctl_set(const struct linux_module_param_info *p, prop_object_t o)
{
	long long v;
	bool b;

	switch (p->type) {
	case MTYPE_bool:
		if (!drm_sysctl_prop_bool(o, &b))
			return EINVAL;
		*(bool *)p->ptr = b;
		return 0;
	case MTYPE_bint:
		if (!drm_sysctl_prop_bool(o, &b))
			return EINVAL;
		*(int *)p->ptr = b;
		return 0;
	case MTYPE_int:
	case MTYPE_hexint:
		if (!drm_sysctl_prop_int(o, &v))
			return EINVAL;
		*(int *)p->ptr = (int)v;
		return 0;
	case MTYPE_uint:
		if (!drm_sysctl_prop_int(o, &v))
			return EINVAL;
		*(unsigned *)p->ptr = (unsigned)v;
		return 0;
	case MTYPE_ulong:
		if (!drm_sysctl_prop_int(o, &v))
			return EINVAL;
		*(unsigned long *)p->ptr = (unsigned long)v;
		return 0;
	case MTYPE_ullong:
		if (!drm_sysctl_prop_int(o, &v))
			return EINVAL;
		*(unsigned long long *)p->ptr = (unsigned long long)v;
		return 0;
	case MTYPE_string:
		if (prop_object_type(o) != PROP_TYPE_STRING)
			return EINVAL;
		if (strlcpy(p->ptr, prop_string_value(o), p->size) >= p->size)
			return ENAMETOOLONG;
		return 0;
	case MTYPE_cb: {
		const struct kernel_param kp = {
			.name = p->dname,
			.ops = p->ops,
			.perm = p->mode,
			.arg = p->ptr,
		};

		if (prop_object_type(o) != PROP_TYPE_STRING)
			return EINVAL;
		if (p->ops->set == NULL)
			return EOPNOTSUPP;
		return -(*p->ops->set)(prop_string_value(o), &kp);
	}
	case MTYPE_charp:
		if (prop_object_type(o) != PROP_TYPE_STRING)
			return EINVAL;
		if (strlen(prop_string_value(o)) >= PAGE_SIZE)
			return ENAMETOOLONG;	/* sysctl shows a page */
		sysctl_lock(true);
		drm_sysctl_set_text(p, prop_string_value(o));
		sysctl_unlock();
		return 0;
	default:
		return EOPNOTSUPP;
	}
}

/*
 * drm_sysctl_apply(def, props)
 *
 *	Set module parameters from a module's properties ("load drmkms
 *	key=value" in boot.cfg, modload -s): each key names a parameter
 *	by its Linux name or its sysctl name.  Unknown or unusable keys
 *	are reported and skipped.
 */
void
drm_sysctl_apply(struct drm_sysctl_def *def, prop_dictionary_t props,
    const char *modname)
{
	prop_object_iterator_t it;
	prop_dictionary_keysym_t k;
	const void * const *b;
	const struct linux_module_param_info *p;
	const char *key;
	int error;

	if (props == NULL || (it = prop_dictionary_iterator(props)) == NULL)
		return;
	while ((k = prop_object_iterator_next(it)) != NULL) {
		key = prop_dictionary_keysym_value(k);
		p = NULL;
		for (b = def->bp; b < (const void * const *)def->ep; b++) {
			if (*b == linux_link_set_anchor)
				continue;
			p = *b;
			if (strcmp(p->dname, key) == 0 ||
			    strcmp(p->name, key) == 0)
				break;
			p = NULL;
		}
		if (p == NULL) {
			printf("%s: unknown parameter `%s' ignored\n",
			    modname, key);
			continue;
		}
		error = drm_sysctl_set(p,
		    prop_dictionary_get_keysym(props, k));
		if (error)
			printf("%s: parameter `%s' not set: error %d\n",
			    modname, key, error);
		else
			aprint_verbose("%s: parameter `%s' set\n", modname,
			    key);
	}
	prop_object_iterator_release(it);
}

void
drm_sysctl_fini(struct drm_sysctl_def *def)
{
	const void * const *b;

	sysctl_teardown(&def->log);

	sysctl_lock(true);
	for (b = def->bp; b < (const void * const *)def->ep; b++) {
		const struct linux_module_param_info *p = *b;

		if (*b != linux_link_set_anchor && p->type == MTYPE_charp)
			drm_sysctl_free_texts(p);
	}
	sysctl_unlock();
}
