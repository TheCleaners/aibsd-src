/*	$NetBSD$	*/

/*
 * Copyright (c) 2027 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _DEV_PCI_PCI_SYSFS_H_
#define _DEV_PCI_PCI_SYSFS_H_

#include <dev/pci/pcivar.h>

struct sysfs_node;

/*
 * The PCI devices in sysfs (pci_sysfs.c), for a driver layer that shows
 * more of one than every device has.  It adds what is its driver's to the
 * device's directory and leaves the rest of it alone.
 */

/*
 * The directory of the function, referenced; NULL if sysfs has none, or
 * if it is claimed already.  The caller adds to it until
 * pci_sysfs_release(), and drops the reference after that.
 */
struct sysfs_node *
	pci_sysfs_claim(pci_chipset_tag_t, int, int, int);

/*
 * Remove all that was added to a claimed directory.  When it returns,
 * no function of what was added runs, or ever will be called again.
 */
void	pci_sysfs_release(struct sysfs_node *);

/* The driver of another name that a claimed device is bound to.  */
void	pci_sysfs_bind(struct sysfs_node *, const char *);
void	pci_sysfs_unbind(struct sysfs_node *);

#endif	/* _DEV_PCI_PCI_SYSFS_H_ */
