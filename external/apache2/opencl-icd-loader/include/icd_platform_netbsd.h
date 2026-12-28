/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * In place of dist/loader/icd_platform.h, which names the systems it
 * knows: every file is compiled with this one first, and it has that
 * one's include guard.
 */
#ifndef _ICD_PLATFORM_H_
#define _ICD_PLATFORM_H_

#define	PATH_SEPARATOR		':'
#define	DIRECTORY_SYMBOL	'/'
#define	ICD_VENDOR_PATH		"/etc/OpenCL/vendors"
#define	LAYER_PATH		"/etc/OpenCL/layers"

#endif
