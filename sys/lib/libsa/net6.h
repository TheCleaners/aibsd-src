/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef __SYS_LIBSA_NET6_H
#define __SYS_LIBSA_NET6_H

/*
 * Booting over IPv6.  Only with LIBSA_INET6, which the loader and libsa
 * (SA_INCLUDE_INET6) have to agree on.
 */

#include <netinet6/netboot6.h>

/*
 * What is known, in the form the kernel gets it.  Before net6_config()
 * the loader puts in what its firmware knows (an address, a DUID).
 */
extern struct nb6_info net6_info;

/* The server of the files, for tftp; the firmware's, at first. */
extern struct nb6_url net6_file;

/* Files come over IPv6: set by the loader once it has chosen. */
extern bool net6_active;

/* A root= the user gave, for the kernel only; NB6_NFS once it is set. */
extern struct nb6_url net6_kroot;

int	net6_config(int);
int	net6_activate(int);
bool	net6_setroot(const char *);
bool	net6_record(struct nb6_info *);
void	net6_show(void);

#endif /* !__SYS_LIBSA_NET6_H */
