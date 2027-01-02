# Copyright (c) 2027 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause

# The PCI devices in sysfs; mounting sysfs loads it.

.include "../Makefile.inc"

.PATH:	${S}/dev/pci

KMOD=	sysfs_pci
SRCS=	pci_sysfs.c

WARNS=	5

.include <bsd.kmodule.mk>
