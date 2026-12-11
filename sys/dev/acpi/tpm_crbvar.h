/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef	_DEV_ACPI_TPM_CRBVAR_H_
#define	_DEV_ACPI_TPM_CRBVAR_H_

struct tpm_softc;

extern const struct tpm_intf tpm_intf_crb;

/* Is this start method of the TPM2 table a CRB the driver can use?  */
bool	tpm_crb_acpi_supported(uint32_t);

/*
 * Map what the TPM2 table and the device's memory resource (none: a
 * size of zero) describe, and hang it on the softc; the interface's
 * init function does the rest.
 */
int	tpm_crb_acpi_attach(struct tpm_softc *, ACPI_HANDLE, uint64_t,
	    uint64_t);
void	tpm_crb_acpi_detach(struct tpm_softc *);

#endif	/* _DEV_ACPI_TPM_CRBVAR_H_ */
