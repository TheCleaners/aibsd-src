/*	$NetBSD: linux_dmi.c,v 1.2 2018/08/27 06:45:44 riastradh Exp $	*/

/*-
 * Copyright (C) 2014 NONAKA Kimihiro <nonaka@netbsd.org>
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_dmi.c,v 1.2 2018/08/27 06:45:44 riastradh Exp $");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/pmf.h>

#if defined(__i386__) || defined(__x86_64__)
#include <dev/smbiosvar.h>
#endif

#include <linux/dmi.h>

/* The firmware string for slot, from pmf(9)'s platform data, or NULL.  */
static const char *
dmi_lookup(enum dmi_field slot)
{
	const char *p = NULL;

	switch (slot) {
	case DMI_NONE:
		return NULL;
	case DMI_BIOS_VENDOR:
		p = pmf_get_platform("bios-vendor");
		break;
	case DMI_BIOS_VERSION:
		p = pmf_get_platform("bios-version");
		break;
	case DMI_BIOS_DATE:
		p = pmf_get_platform("bios-date");
		break;
	case DMI_SYS_VENDOR:
		p = pmf_get_platform("system-vendor");
		break;
	case DMI_PRODUCT_NAME:
		p = pmf_get_platform("system-product");
		break;
	case DMI_PRODUCT_VERSION:
		p = pmf_get_platform("system-version");
		break;
	case DMI_PRODUCT_SERIAL:
		p = pmf_get_platform("system-serial");
		break;
	case DMI_PRODUCT_UUID:
		p = pmf_get_platform("system-uuid");
		break;
	case DMI_PRODUCT_SKU:
		p = pmf_get_platform("system-sku");
		break;
	case DMI_PRODUCT_FAMILY:
		p = pmf_get_platform("system-family");
		break;
	case DMI_BOARD_VENDOR:
		p = pmf_get_platform("board-vendor");
		break;
	case DMI_BOARD_NAME:
		p = pmf_get_platform("board-product");
		break;
	case DMI_BOARD_VERSION:
		p = pmf_get_platform("board-version");
		break;
	case DMI_BOARD_SERIAL:
		p = pmf_get_platform("board-serial");
		break;
	case DMI_BOARD_ASSET_TAG:
		p = pmf_get_platform("board-asset-tag");
		break;
	case DMI_CHASSIS_VENDOR:
		p = pmf_get_platform("chassis-vendor");
		break;
	case DMI_CHASSIS_VERSION:
		p = pmf_get_platform("chassis-version");
		break;
	case DMI_CHASSIS_SERIAL:
		p = pmf_get_platform("chassis-serial");
		break;
	case DMI_CHASSIS_ASSET_TAG:
		p = pmf_get_platform("chassis-asset-tag");
		break;
	case DMI_CHASSIS_TYPE:
		/*
		 * Linux's is the type's number in decimal; the platform
		 * dictionary has the type's name only.
		 */
		return NULL;
	case DMI_STRING_MAX:
	default:
		aprint_error("%s: unknown DMI field(%d)\n", __func__, slot);
		return NULL;
	}
	return p;
}

bool
dmi_match(enum dmi_field slot, const char *text)
{
	const char *p = dmi_lookup(slot);

	return p != NULL && strcmp(p, text) == 0;
}

/* The firmware's string for field, or NULL if unknown.  */
const char *
dmi_get_system_info(int field)
{

	return dmi_lookup(field);
}

static bool
dmi_found(const struct dmi_system_id *dsi)
{
	int i;

	for (i = 0; i < __arraycount(dsi->matches); i++) {
		if (dsi->matches[i].slot == DMI_NONE)
			break;
		if (!dmi_match(dsi->matches[i].slot, dsi->matches[i].substr))
			return false;
	}
	return true;
}

int
dmi_check_system(const struct dmi_system_id *sysid)
{
	const struct dmi_system_id *dsi;
	int num = 0;

	for (dsi = sysid; dsi->matches[0].slot != DMI_NONE; dsi++) {
		if (dmi_found(dsi)) {
			num++;
			if (dsi->callback && dsi->callback(dsi))
				break;
		}
	}
	return num;
}

/* The first entry of the list that matches this machine, or NULL.  */
const struct dmi_system_id *
dmi_first_match(const struct dmi_system_id *sysid)
{
	const struct dmi_system_id *dsi;

	for (dsi = sysid; dsi->matches[0].slot != DMI_NONE; dsi++) {
		if (dmi_found(dsi))
			return dsi;
	}
	return NULL;
}

/*
 * dmi_walk(func, cookie)
 *
 *	Call func with each structure of the firmware's table.  -ENXIO if
 *	there is none.  XXX Only x86 kernels keep it.
 */
int
dmi_walk(void (*func)(const struct dmi_header *, void *), void *cookie)
{
#if defined(__i386__) || defined(__x86_64__)
	struct smbtable st;
	bool found = false;
	unsigned type;

	CTASSERT(sizeof(struct dmi_header) == sizeof(struct smbtblhdr));
	for (type = 0; type <= UINT8_MAX; type++) {
		st.cookie = 0;
		while (smbios_find_table(type, &st)) {
			found = true;
			(*func)((const struct dmi_header *)st.hdr, cookie);
		}
	}
	return found ? 0 : -ENXIO;
#else
	return -ENXIO;
#endif
}
