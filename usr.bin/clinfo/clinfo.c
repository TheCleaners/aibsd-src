/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * clinfo: show the OpenCL platforms (drivers) and their devices.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>

#include <err.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <util.h>

#include <CL/cl.h>
#include <CL/cl_ext.h>

enum kind {
	STR,		/* text */
	WORDS,		/* text, one word a line */
	BOOL,		/* cl_bool */
	UINT,		/* cl_uint */
	ULONG,		/* cl_ulong */
	SIZE,		/* size_t */
	SIZES,		/* size_t[] */
	BYTES,		/* cl_ulong, a size of memory */
	BYTESZ,		/* size_t, a size of memory */
	MHZ,		/* cl_uint */
	NSEC,		/* size_t */
	HEX,		/* cl_uint */
	BITS		/* cl_bitfield, with names */
};

struct bit {
	cl_bitfield	bit;
	const char	*name;
};

struct prop {
	cl_uint		id;
	const char	*name;
	enum kind	kind;
	const struct bit *bits;
};

static const struct bit type_bits[] = {
	{ CL_DEVICE_TYPE_CPU, "CPU" },
	{ CL_DEVICE_TYPE_GPU, "GPU" },
	{ CL_DEVICE_TYPE_ACCELERATOR, "accelerator" },
	{ CL_DEVICE_TYPE_CUSTOM, "custom" },
	{ CL_DEVICE_TYPE_DEFAULT, "default" },
	{ 0, NULL }
};

static const struct bit fp_bits[] = {
	{ CL_FP_DENORM, "denormals" },
	{ CL_FP_INF_NAN, "infinity and NaN" },
	{ CL_FP_ROUND_TO_NEAREST, "round to nearest" },
	{ CL_FP_ROUND_TO_ZERO, "round to zero" },
	{ CL_FP_ROUND_TO_INF, "round to infinity" },
	{ CL_FP_FMA, "fused multiply-add" },
	{ CL_FP_SOFT_FLOAT, "in software" },
	{ CL_FP_CORRECTLY_ROUNDED_DIVIDE_SQRT, "exact divide and sqrt" },
	{ 0, NULL }
};

static const struct bit svm_bits[] = {
	{ CL_DEVICE_SVM_COARSE_GRAIN_BUFFER, "coarse-grain buffer" },
	{ CL_DEVICE_SVM_FINE_GRAIN_BUFFER, "fine-grain buffer" },
	{ CL_DEVICE_SVM_FINE_GRAIN_SYSTEM, "fine-grain system" },
	{ CL_DEVICE_SVM_ATOMICS, "atomics" },
	{ 0, NULL }
};

static const struct bit queue_bits[] = {
	{ CL_QUEUE_OUT_OF_ORDER_EXEC_MODE_ENABLE, "out of order" },
	{ CL_QUEUE_PROFILING_ENABLE, "profiling" },
	{ 0, NULL }
};

static const struct bit exec_bits[] = {
	{ CL_EXEC_KERNEL, "OpenCL kernels" },
	{ CL_EXEC_NATIVE_KERNEL, "native kernels" },
	{ 0, NULL }
};

static const struct prop platform_props[] = {
	{ CL_PLATFORM_NAME, "Platform", STR, NULL },
	{ CL_PLATFORM_VENDOR, "Vendor", STR, NULL },
	{ CL_PLATFORM_VERSION, "Version", STR, NULL },
	{ CL_PLATFORM_PROFILE, "Profile", STR, NULL },
	{ CL_PLATFORM_EXTENSIONS, "Extensions", WORDS, NULL },
};

#define	VEC(T, n)							      \
	{ CL_DEVICE_PREFERRED_VECTOR_WIDTH_##T,				      \
	    "Preferred vector width, " n, UINT, NULL },			      \
	{ CL_DEVICE_NATIVE_VECTOR_WIDTH_##T,				      \
	    "Native vector width, " n, UINT, NULL }

static const struct prop device_props[] = {
	{ CL_DEVICE_NAME, "Device", STR, NULL },
	{ CL_DEVICE_TYPE, "Type", BITS, type_bits },
	{ CL_DEVICE_VENDOR, "Vendor", STR, NULL },
	{ CL_DEVICE_VENDOR_ID, "Vendor ID", HEX, NULL },
	{ CL_DEVICE_VERSION, "Version", STR, NULL },
	{ CL_DRIVER_VERSION, "Driver version", STR, NULL },
	{ CL_DEVICE_OPENCL_C_VERSION, "OpenCL C version", STR, NULL },
	{ CL_DEVICE_IL_VERSION, "Intermediate languages", STR, NULL },
	{ CL_DEVICE_PROFILE, "Profile", STR, NULL },
	{ CL_DEVICE_AVAILABLE, "Available", BOOL, NULL },
	{ CL_DEVICE_COMPILER_AVAILABLE, "Compiler", BOOL, NULL },
	{ CL_DEVICE_LINKER_AVAILABLE, "Linker", BOOL, NULL },
	{ CL_DEVICE_EXECUTION_CAPABILITIES, "Runs", BITS, exec_bits },
	{ CL_DEVICE_QUEUE_ON_HOST_PROPERTIES, "Queues", BITS, queue_bits },
	{ CL_DEVICE_PROFILING_TIMER_RESOLUTION, "Profiling timer", NSEC,
	    NULL },
	{ CL_DEVICE_MAX_COMPUTE_UNITS, "Compute units", UINT, NULL },
	{ CL_DEVICE_MAX_CLOCK_FREQUENCY, "Highest clock", MHZ, NULL },
	{ CL_DEVICE_MAX_WORK_ITEM_SIZES, "Work item sizes", SIZES, NULL },
	{ CL_DEVICE_MAX_WORK_GROUP_SIZE, "Work group size", SIZE, NULL },
	{ CL_DEVICE_MAX_NUM_SUB_GROUPS, "Sub-groups in a group", UINT, NULL },
	{ CL_DEVICE_ADDRESS_BITS, "Address bits", UINT, NULL },
	{ CL_DEVICE_ENDIAN_LITTLE, "Little endian", BOOL, NULL },
	{ CL_DEVICE_SINGLE_FP_CONFIG, "Single precision", BITS, fp_bits },
	{ CL_DEVICE_DOUBLE_FP_CONFIG, "Double precision", BITS, fp_bits },
	VEC(CHAR, "char"),
	VEC(SHORT, "short"),
	VEC(INT, "int"),
	VEC(LONG, "long"),
	VEC(HALF, "half"),
	VEC(FLOAT, "float"),
	VEC(DOUBLE, "double"),
	{ CL_DEVICE_GLOBAL_MEM_SIZE, "Global memory", BYTES, NULL },
	{ CL_DEVICE_MAX_MEM_ALLOC_SIZE, "Largest allocation", BYTES, NULL },
	{ CL_DEVICE_GLOBAL_MEM_CACHE_SIZE, "Global memory cache", BYTES,
	    NULL },
	{ CL_DEVICE_GLOBAL_MEM_CACHELINE_SIZE, "Cache line", UINT, NULL },
	{ CL_DEVICE_LOCAL_MEM_SIZE, "Local memory", BYTES, NULL },
	{ CL_DEVICE_MAX_CONSTANT_BUFFER_SIZE, "Largest constant buffer",
	    BYTES, NULL },
	{ CL_DEVICE_MAX_PARAMETER_SIZE, "Kernel argument size", BYTESZ, NULL },
	{ CL_DEVICE_PRINTF_BUFFER_SIZE, "printf buffer", BYTESZ, NULL },
	{ CL_DEVICE_ERROR_CORRECTION_SUPPORT, "Error-correcting memory", BOOL,
	    NULL },
	{ CL_DEVICE_HOST_UNIFIED_MEMORY, "Memory shared with the host", BOOL,
	    NULL },
	{ CL_DEVICE_SVM_CAPABILITIES, "Shared virtual memory", BITS,
	    svm_bits },
	{ CL_DEVICE_IMAGE_SUPPORT, "Images", BOOL, NULL },
	{ CL_DEVICE_IMAGE2D_MAX_WIDTH, "2D image width", SIZE, NULL },
	{ CL_DEVICE_IMAGE2D_MAX_HEIGHT, "2D image height", SIZE, NULL },
	{ CL_DEVICE_IMAGE3D_MAX_WIDTH, "3D image width", SIZE, NULL },
	{ CL_DEVICE_IMAGE3D_MAX_HEIGHT, "3D image height", SIZE, NULL },
	{ CL_DEVICE_IMAGE3D_MAX_DEPTH, "3D image depth", SIZE, NULL },
	{ CL_DEVICE_MAX_SAMPLERS, "Samplers", UINT, NULL },
	{ CL_DEVICE_BUILT_IN_KERNELS, "Built-in kernels", STR, NULL },
	{ CL_DEVICE_EXTENSIONS, "Extensions", WORDS, NULL },
};

static void *
get(cl_platform_id p, cl_device_id d, cl_uint id, size_t *lenp, cl_int *errp)
{
	size_t len = 0;
	char *buf;

	*errp = d != NULL ? clGetDeviceInfo(d, id, 0, NULL, &len) :
	    clGetPlatformInfo(p, id, 0, NULL, &len);
	if (*errp != CL_SUCCESS)
		return NULL;
	/* Always ends in a NUL, whatever the driver does. */
	buf = ecalloc(1, len + sizeof(cl_ulong));
	*errp = d != NULL ? clGetDeviceInfo(d, id, len, buf, NULL) :
	    clGetPlatformInfo(p, id, len, buf, NULL);
	if (*errp != CL_SUCCESS) {
		free(buf);
		return NULL;
	}
	*lenp = len;
	return buf;
}

/* Text of the driver's: no control characters on the terminal. */
static void
text(const char *s, size_t n)
{

	for (; n > 0 && *s != '\0'; s++, n--)
		putchar((unsigned char)*s < ' ' || *s == 0x7f ? '?' : *s);
}

static void
label(int indent, const char *name)
{

	printf("%*s%-*s ", indent, "", 34 - indent, name);
}

static void
bytes(uint64_t v)
{
	char h[6];

	printf("%" PRIu64, v);
	if (v >= 1024 && v <= INT64_MAX && humanize_number(h, sizeof(h),
	    (int64_t)v, "B", HN_AUTOSCALE, HN_DECIMAL | HN_NOSPACE) != -1)
		printf(" (%s)", h);
}

static void
show(cl_platform_id p, cl_device_id d, const struct prop *pr, int indent)
{
	const struct bit *b;
	const char *s, *sep;
	cl_bitfield bits;
	cl_ulong ul = 0;
	cl_uint ui = 0;
	size_t len, i, n, sz = 0;
	cl_int error;
	bool first;
	char *v;

	if ((v = get(p, d, pr->id, &len, &error)) == NULL) {
		/* A property of a later version than the driver's. */
		if (error == CL_INVALID_VALUE)
			return;
		label(indent, pr->name);
		printf("(error %d)\n", error);
		return;
	}
	memcpy(&ui, v, MIN(len, sizeof(ui)));
	memcpy(&ul, v, MIN(len, sizeof(ul)));
	memcpy(&sz, v, MIN(len, sizeof(sz)));
	label(indent, pr->name);
	switch (pr->kind) {
	case STR:
		text(v[0] == '\0' ? "-" : v, SIZE_MAX);
		break;
	case WORDS:
		first = true;
		for (s = v + strspn(v, " "); *s != '\0';
		    s += n, s += strspn(s, " ")) {
			n = strcspn(s, " ");
			if (!first)
				printf("\n%*s", 35, "");
			text(s, n);
			first = false;
		}
		if (first)
			putchar('-');
		break;
	case BOOL:
		printf("%s", ui ? "yes" : "no");
		break;
	case UINT:
		printf("%u", ui);
		break;
	case HEX:
		printf("0x%x", ui);
		break;
	case MHZ:
		printf("%u MHz", ui);
		break;
	case ULONG:
		printf("%" PRIu64, (uint64_t)ul);
		break;
	case SIZE:
		printf("%zu", sz);
		break;
	case SIZES:
		for (i = 0; i + sizeof(sz) <= len; i += sizeof(sz)) {
			memcpy(&sz, v + i, sizeof(sz));
			printf("%s%zu", i == 0 ? "" : " x ", sz);
		}
		break;
	case BYTES:
		bytes(ul);
		break;
	case BYTESZ:
		bytes(sz);
		break;
	case NSEC:
		printf("%zu ns", sz);
		break;
	case BITS:
		sep = "";
		bits = ul;
		for (b = pr->bits; b->name != NULL; b++) {
			if ((bits & b->bit) == 0)
				continue;
			printf("%s%s", sep, b->name);
			bits &= ~b->bit;
			sep = ", ";
		}
		if (bits != 0)
			printf("%s0x%" PRIx64, sep, (uint64_t)bits);
		else if (ul == 0)
			printf("none");
		break;
	}
	putchar('\n');
	free(v);
}

static void
name(cl_platform_id p, cl_device_id d, cl_uint id)
{
	cl_int error;
	size_t len;
	char *v;

	if ((v = get(p, d, id, &len, &error)) == NULL)
		printf("(error %d)", error);
	else
		text(v, SIZE_MAX);
	putchar('\n');
	free(v);
}

__dead static void
usage(void)
{

	fprintf(stderr, "usage: %s [-l]\n", getprogname());
	exit(EXIT_FAILURE);
}

int
main(int argc, char *argv[])
{
	cl_platform_id *platforms = NULL;
	cl_device_id *devices;
	cl_uint nplatforms = 0, ndevices, i, j;
	bool list = false;
	size_t k;
	cl_int error;
	int ch, rv = EXIT_SUCCESS;

	setprogname(argv[0]);
	while ((ch = getopt(argc, argv, "l")) != -1) {
		switch (ch) {
		case 'l':
			list = true;
			break;
		default:
			usage();
		}
	}
	if (argc != optind)
		usage();

	error = clGetPlatformIDs(0, NULL, &nplatforms);
	/* The loader's answer when it finds no driver. */
	if (error == CL_PLATFORM_NOT_FOUND_KHR)
		nplatforms = 0;
	else if (error != CL_SUCCESS)
		errx(EXIT_FAILURE, "clGetPlatformIDs: error %d", error);
	if (nplatforms > 0) {
		platforms = ecalloc(nplatforms, sizeof(*platforms));
		error = clGetPlatformIDs(nplatforms, platforms, NULL);
		if (error != CL_SUCCESS)
			errx(EXIT_FAILURE, "clGetPlatformIDs: error %d",
			    error);
	}

	if (!list)
		printf("%-34s %u\n", "Platforms", nplatforms);
	for (i = 0; i < nplatforms; i++) {
		if (list) {
			printf("Platform %u: ", i);
			name(platforms[i], NULL, CL_PLATFORM_NAME);
		} else {
			putchar('\n');
			for (k = 0; k < __arraycount(platform_props); k++)
				show(platforms[i], NULL, &platform_props[k],
				    0);
		}

		ndevices = 0;
		devices = NULL;
		error = clGetDeviceIDs(platforms[i], CL_DEVICE_TYPE_ALL, 0,
		    NULL, &ndevices);
		if (error == CL_DEVICE_NOT_FOUND)
			ndevices = 0;
		else if (error == CL_SUCCESS && ndevices > 0) {
			devices = ecalloc(ndevices, sizeof(*devices));
			error = clGetDeviceIDs(platforms[i],
			    CL_DEVICE_TYPE_ALL, ndevices, devices, NULL);
		}
		if (error != CL_SUCCESS && error != CL_DEVICE_NOT_FOUND) {
			warnx("platform %u: clGetDeviceIDs: error %d", i,
			    error);
			rv = EXIT_FAILURE;
			free(devices);
			continue;
		}
		if (!list)
			printf("%-34s %u\n", "Devices", ndevices);
		for (j = 0; j < ndevices; j++) {
			if (list) {
				printf("  Device %u: ", j);
				name(platforms[i], devices[j],
				    CL_DEVICE_NAME);
				continue;
			}
			putchar('\n');
			for (k = 0; k < __arraycount(device_props); k++)
				show(platforms[i], devices[j],
				    &device_props[k], 2);
		}
		free(devices);
	}
	free(platforms);
	if (fflush(stdout) == EOF || ferror(stdout))
		err(EXIT_FAILURE, "stdout");
	return rv;
}
