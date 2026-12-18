/*	$NetBSD: textdomain.c,v 1.14 2015/05/29 12:26:28 christos Exp $	*/

/*-
 * Copyright (c) 2000, 2001 Citrus Project,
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD: textdomain.c,v 1.14 2015/05/29 12:26:28 christos Exp $");

#include "namespace.h"

#include <sys/param.h>

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <libintl.h>
#include "reentrant.h"
#include "libintl_local.h"
#include "pathnames.h"

static struct domainbinding __default_binding = {
	.path = { _PATH_TEXTDOMAIN },
	.domainname = { DEFAULT_DOMAINNAME },
};
struct domainbinding *__bindings = &__default_binding;
char __current_domainname[PATH_MAX] = DEFAULT_DOMAINNAME;

static struct domainbinding *domainbinding_lookup(const char *, int);

__weak_alias(textdomain, _textdomain)
__weak_alias(bindtextdomain, _bindtextdomain)
__weak_alias(bind_textdomain_codeset, _bind_textdomain_codeset)

/*
 * The bindings and the current domain are read by every lookup;
 * writers take the lock exclusively.  See gettext.c.
 */
__dso_hidden rwlock_t __intl_lock = RWLOCK_INITIALIZER;

/*
 * set the default domainname for dcngettext() and friends.
 */
char *
textdomain(const char *domainname)
{

	/* NULL pointer gives the current setting */
	if (!domainname)
		return __current_domainname;

	if (strlen(domainname) + 1 > sizeof(__current_domainname))
		return NULL;

	rwlock_wrlock(&__intl_lock);
	/* empty string sets the value back to the default */
	if (!*domainname) {
		strlcpy(__current_domainname, DEFAULT_DOMAINNAME,
		    sizeof(__current_domainname));
	} else {
		strlcpy(__current_domainname, domainname,
		    sizeof(__current_domainname));
	}
	rwlock_unlock(&__intl_lock);
	return __current_domainname;
}

char *
bindtextdomain(const char *domainname, const char *dirname)
{
	struct domainbinding *p;
	char *path;
	size_t len;

	/* NULL pointer or empty string returns NULL with no operation */
	if (!domainname || !*domainname)
		return NULL;

	if (dirname && (strlen(dirname) + 1 > sizeof(p->path)))
		return NULL;

	if (strlen(domainname) + 1 > sizeof(p->domainname))
		return NULL;

	rwlock_wrlock(&__intl_lock);
	p = domainbinding_lookup(domainname, (dirname != NULL));
	if (!dirname) {
		path = p ? p->path : __UNCONST(_PATH_TEXTDOMAIN);
	} else if (p == NULL) {
		path = NULL;
	} else {
		/* trailing slashes are discarded (but "/" stays "/") */
		len = strlen(dirname);
		while (len > 1 && dirname[len - 1] == '/')
			len--;
		memcpy(p->path, dirname, len);
		p->path[len] = '\0';
		path = p->path;
	}
	rwlock_unlock(&__intl_lock);

	return path;
}

char *
bind_textdomain_codeset(const char *domainname, const char *codeset)
{
	struct domainbinding *p;
	char *old, *result;

	if (!domainname || !*domainname)
		return NULL;
	if (strlen(domainname) + 1 > sizeof(p->domainname))
		return NULL;

	rwlock_wrlock(&__intl_lock);
	p = domainbinding_lookup(domainname, (codeset != NULL));
	if (p == NULL) {
		result = NULL;
	} else if (codeset) {
		/*
		 * The old name is not freed: a caller may still hold it,
		 * and a lookup in another thread may be converting to it.
		 */
		old = p->codeset;
		p->codeset = strdup(codeset);
		if (p->codeset == NULL)
			p->codeset = old;
		result = p->codeset;
	} else
		result = p->codeset;
	rwlock_unlock(&__intl_lock);

	return result;
}

/*
 * lookup binding for the domainname
 */
static struct domainbinding *
domainbinding_lookup(const char *domainname, int alloc)
{
	struct domainbinding *p;

	for (p = __bindings; p; p = p->next)
		if (strcmp(p->domainname, domainname) == 0)
			break;

	if (!p && alloc) {
		p = (struct domainbinding *)malloc(sizeof(*p));
		if (!p)
			return NULL;
		memset(p, 0, sizeof(*p));
		p->next = __bindings;
		strlcpy(p->domainname, domainname, sizeof(p->domainname));
		__bindings = p;
	}

	return p;
}
