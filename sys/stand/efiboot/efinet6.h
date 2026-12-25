/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _EFINET6_H_
#define _EFINET6_H_

/* The part of a network boot over IPv6 that both UEFI loaders share. */

int	efi_net6_multicast(EFI_SIMPLE_NETWORK *,
	    const u_char (*)[ETHER_ADDR_LEN], u_int);
void	efi_net6_probe(EFI_HANDLE, EFI_DEVICE_PATH *);
int	efi_net6_getparams(int, int (*)(int, bool));

#endif /* !_EFINET6_H_ */
