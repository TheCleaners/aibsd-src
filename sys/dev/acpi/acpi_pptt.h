/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _DEV_ACPI_ACPI_PPTT_H_
#define _DEV_ACPI_ACPI_PPTT_H_

struct cpu_info;

void	acpi_pptt_cpu_caches(struct cpu_info *, uint32_t);

#endif /* !_DEV_ACPI_ACPI_PPTT_H_ */
