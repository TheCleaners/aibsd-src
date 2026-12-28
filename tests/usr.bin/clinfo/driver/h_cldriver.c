/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * An OpenCL driver with one device that can do nothing but be asked:
 * for the loader and clinfo.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>

#include <stdlib.h>
#include <string.h>

#include <CL/cl.h>
#include <CL/cl_ext.h>
#include <CL/cl_icd.h>

/* The loader finds the driver's functions through each object. */
static struct _cl_platform_id {
	const cl_icd_dispatch	*dispatch;
} platform;
static struct _cl_device_id {
	const cl_icd_dispatch	*dispatch;
} device;

static cl_int
put(const void *v, size_t len, size_t size, void *buf, size_t *lenp)
{

	if (buf != NULL) {
		if (size < len)
			return CL_INVALID_VALUE;
		memcpy(buf, v, len);
	}
	if (lenp != NULL)
		*lenp = len;
	return CL_SUCCESS;
}
#define	PUTS(s)	put((s), strlen(s) + 1, size, buf, lenp)
#define	PUT(T, v)	put(&(T){ v }, sizeof(T), size, buf, lenp)

static cl_int CL_API_CALL
platform_info(cl_platform_id p, cl_platform_info what, size_t size, void *buf,
    size_t *lenp)
{

	switch (what) {
	case CL_PLATFORM_NAME:
		return PUTS("Test platform");
	case CL_PLATFORM_VENDOR:
		return PUTS("Nobody\033[2J");
	case CL_PLATFORM_VERSION:
		return PUTS("OpenCL 1.2 test");
	case CL_PLATFORM_PROFILE:
		return PUTS("FULL_PROFILE");
	case CL_PLATFORM_EXTENSIONS:
		return PUTS("cl_khr_icd  cl_test_two ");
	case CL_PLATFORM_ICD_SUFFIX_KHR:
		return PUTS("TEST");
	default:
		return CL_INVALID_VALUE;
	}
}

static cl_int CL_API_CALL
device_ids(cl_platform_id p, cl_device_type type, cl_uint n,
    cl_device_id *devices, cl_uint *np)
{
	const char *e = getenv("H_CLDRIVER");

	if (e != NULL && strcmp(e, "nodevice") == 0)
		return CL_DEVICE_NOT_FOUND;
	if (e != NULL && strcmp(e, "broken") == 0)
		return CL_OUT_OF_HOST_MEMORY;
	if (n > 0 && devices != NULL)
		devices[0] = &device;
	if (np != NULL)
		*np = 1;
	return CL_SUCCESS;
}

static cl_int CL_API_CALL
device_info(cl_device_id d, cl_device_info what, size_t size, void *buf,
    size_t *lenp)
{
	static const size_t sizes[3] = { 64, 32, 16 };

	switch (what) {
	case CL_DEVICE_NAME:
		return PUTS("Test device");
	case CL_DEVICE_TYPE:
		return PUT(cl_device_type, CL_DEVICE_TYPE_GPU | 1U << 20);
	case CL_DEVICE_MAX_COMPUTE_UNITS:
		return PUT(cl_uint, 7);
	case CL_DEVICE_MAX_CLOCK_FREQUENCY:
		return PUT(cl_uint, 1234);
	case CL_DEVICE_AVAILABLE:
		return PUT(cl_bool, CL_TRUE);
	case CL_DEVICE_IMAGE_SUPPORT:
		return PUT(cl_bool, CL_FALSE);
	case CL_DEVICE_GLOBAL_MEM_SIZE:
		return PUT(cl_ulong, (cl_ulong)6 << 30);
	case CL_DEVICE_MAX_WORK_GROUP_SIZE:
		return PUT(size_t, 256);
	case CL_DEVICE_MAX_WORK_ITEM_SIZES:
		return put(sizes, sizeof(sizes), size, buf, lenp);
	case CL_DEVICE_LOCAL_MEM_SIZE:
		return CL_OUT_OF_RESOURCES;
	default:
		return CL_INVALID_VALUE;
	}
}

static const cl_icd_dispatch dispatch = {
	.clGetPlatformInfo = platform_info,
	.clGetDeviceIDs = device_ids,
	.clGetDeviceInfo = device_info,
};

static cl_int CL_API_CALL
platform_ids(cl_uint n, cl_platform_id *platforms, cl_uint *np)
{

	platform.dispatch = &dispatch;
	device.dispatch = &dispatch;
	if (n > 0 && platforms != NULL)
		platforms[0] = &platform;
	if (np != NULL)
		*np = 1;
	return CL_SUCCESS;
}

CL_API_ENTRY void * CL_API_CALL
clGetExtensionFunctionAddress(const char *name)
{

	if (strcmp(name, "clIcdGetPlatformIDsKHR") == 0)
		return (void *)platform_ids;
	return NULL;
}
