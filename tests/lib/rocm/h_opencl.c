/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * OpenCL: build from source, run, compare every result with the CPU's.
 * h_opencl [platform name part]	(default: AMD)
 */
#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char src[] =
"__kernel void vadd(__global const int *a, __global const int *b, __global int *c)\n"
"{ size_t i = get_global_id(0); c[i] = a[i] + b[i]; }\n"
"__kernel void sel(__global const uint *a, __global const int *b, __global uint *c)\n"
"{ size_t i = get_global_id(0); uint4 v = vload4(i, a); int4 m = vload4(i, b);\n"
"  vstore4(select(v, v.wzyx, m) ^ bitselect(v, v.yxwz, (uint4)0x0f0f0f0f), i, c); }\n"
"__kernel void flt(__global const float *a, __global const float *b, __global float *c)\n"
"{ size_t i = get_global_id(0); c[i] = fma(a[i], b[i], 0.75f); }\n";

#define N (1 << 20)
static uint32_t a[N], b[N], c[N], w[N];

static void ck(cl_int e, const char *what)
{
	if (e != CL_SUCCESS) {
		printf("%s: error %d\nFAIL\n", what, e);
		exit(1);
	}
}

static int cmp(const char *name)
{
	size_t bad = 0;
	for (size_t i = 0; i < N; i++)
		if (c[i] != w[i] && bad++ < 4)
			printf("  %s[%zu]: got %08x, want %08x\n", name, i, c[i], w[i]);
	printf("%s %s: %zu of %d wrong\n", bad ? "FAIL" : "PASS", name, bad, N);
	return bad != 0;
}

int main(int argc, char **argv)
{
	cl_platform_id p[16], pl = NULL;
	cl_device_id d;
	cl_uint n = 0;
	cl_int e;
	char s[256];
	int fails = 0;

	setvbuf(stdout, NULL, _IOLBF, 0);
	ck(clGetPlatformIDs(16, p, &n), "clGetPlatformIDs");
	for (cl_uint i = 0; i < n && i < 16; i++) {
		s[0] = 0;
		clGetPlatformInfo(p[i], CL_PLATFORM_NAME, sizeof(s), s, NULL);
		printf("platform %u: %s\n", i, s);
		if (pl == NULL && strstr(s, argc > 1 ? argv[1] : "AMD") != NULL)
			pl = p[i];
	}
	if (pl == NULL) {
		printf("no such platform\nFAIL\n");
		return 1;
	}
	ck(clGetDeviceIDs(pl, CL_DEVICE_TYPE_GPU, 1, &d, NULL), "clGetDeviceIDs");
	clGetDeviceInfo(d, CL_DEVICE_NAME, sizeof(s), s, NULL);
	printf("device: %s\n", s);
	cl_context x = clCreateContext(NULL, 1, &d, NULL, NULL, &e); ck(e, "context");
	cl_command_queue q = clCreateCommandQueue(x, d, 0, &e); ck(e, "queue");
	const char *sp = src;
	cl_program pr = clCreateProgramWithSource(x, 1, &sp, NULL, &e); ck(e, "program");
	e = clBuildProgram(pr, 1, &d, "", NULL, NULL);
	if (e != CL_SUCCESS) {
		static char log[65536];
		clGetProgramBuildInfo(pr, d, CL_PROGRAM_BUILD_LOG, sizeof(log) - 1, log, NULL);
		puts(log);
	}
	ck(e, "build");
	cl_mem ma = clCreateBuffer(x, CL_MEM_READ_ONLY, sizeof(a), NULL, &e); ck(e, "buffer a");
	cl_mem mb = clCreateBuffer(x, CL_MEM_READ_ONLY, sizeof(b), NULL, &e); ck(e, "buffer b");
	cl_mem mc = clCreateBuffer(x, CL_MEM_READ_WRITE, sizeof(c), NULL, &e); ck(e, "buffer c");
	static const char *const names[] = { "vadd", "sel", "flt" };
	uint32_t r = 1;
	for (int k = 0; k < 3; k++) {
		for (size_t i = 0; i < N; i++) {
			r = r * 1664525u + 1013904223u; a[i] = r ^ (r >> 13);
			r = r * 1664525u + 1013904223u; b[i] = r ^ (r >> 13);
			if (k == 2) {	/* finite floats, -128..128 */
				float f = (float)(int32_t)a[i] / 16777216.0f, g = (float)(int32_t)b[i] / 16777216.0f;
				memcpy(&a[i], &f, 4); memcpy(&b[i], &g, 4);
				f = __builtin_fmaf(f, g, 0.75f); memcpy(&w[i], &f, 4);
			}
		}
		if (k == 0)
			for (size_t i = 0; i < N; i++) w[i] = a[i] + b[i];
		if (k == 1)
			for (size_t i = 0; i < N; i++) {
				size_t v = i & ~(size_t)3, j = i & 3;
				uint32_t sl = (b[i] >> 31) ? a[v + 3 - j] : a[i];
				w[i] = sl ^ ((a[i] & ~0x0f0f0f0fu) | (a[v + (j ^ 1)] & 0x0f0f0f0fu));
			}
		size_t g = k == 1 ? N / 4 : N;
		cl_kernel kn = clCreateKernel(pr, names[k], &e); ck(e, names[k]);
		ck(clEnqueueWriteBuffer(q, ma, CL_TRUE, 0, sizeof(a), a, 0, NULL, NULL), "write a");
		ck(clEnqueueWriteBuffer(q, mb, CL_TRUE, 0, sizeof(b), b, 0, NULL, NULL), "write b");
		ck(clSetKernelArg(kn, 0, sizeof(ma), &ma), "arg 0");
		ck(clSetKernelArg(kn, 1, sizeof(mb), &mb), "arg 1");
		ck(clSetKernelArg(kn, 2, sizeof(mc), &mc), "arg 2");
		ck(clEnqueueNDRangeKernel(q, kn, 1, NULL, &g, NULL, 0, NULL, NULL), "run");
		memset(c, 0, sizeof(c));
		ck(clEnqueueReadBuffer(q, mc, CL_TRUE, 0, sizeof(c), c, 0, NULL, NULL), "read");
		fails += cmp(names[k]);
		clReleaseKernel(kn);
	}
	puts(fails ? "FAIL" : "PASS");
	return fails != 0;
}
