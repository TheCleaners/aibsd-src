/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * hipRTC: compile a kernel at run time, load it, compare with the CPU.
 */
#include <hip/hip_runtime.h>
#include <hip/hiprtc.h>
#include <cstdio>
#include <string>
#include <vector>

static const char src[] =
"extern \"C\" __global__ void k(const int *a, int *b, int n) {\n"
"  int i = blockIdx.x * blockDim.x + threadIdx.x;\n"
"  if (i < n) b[i] = a[i] * 3 + i; }\n";

#define HIP(x) do { hipError_t e = (x); if (e) { printf("%s: %s\nFAIL\n", #x, hipGetErrorString(e)); return 1; } } while (0)

int main()
{
	const int n = 100000;
	hipDeviceProp_t p;
	HIP(hipInit(0));
	HIP(hipGetDeviceProperties(&p, 0));
	std::string arch = std::string("--offload-arch=") + p.gcnArchName;
	const char *opt[] = { arch.c_str() };
	hiprtcProgram pr;
	hiprtcResult r = hiprtcCreateProgram(&pr, src, "k.hip", 0, nullptr, nullptr);
	if (r == HIPRTC_SUCCESS)
		r = hiprtcCompileProgram(pr, 1, opt);
	size_t z = 0;
	hiprtcGetProgramLogSize(pr, &z);
	if (z > 1) {
		std::string l(z, 0);
		hiprtcGetProgramLog(pr, l.data());
		puts(l.c_str());
	}
	if (r != HIPRTC_SUCCESS) {
		printf("hiprtc: %s\nFAIL\n", hiprtcGetErrorString(r));
		return 1;
	}
	hiprtcGetCodeSize(pr, &z);
	std::vector<char> co(z);
	hiprtcGetCode(pr, co.data());
	printf("compiled for %s: %zu bytes\n", p.gcnArchName, z);
	hipModule_t m;
	hipFunction_t f;
	HIP(hipModuleLoadData(&m, co.data()));
	HIP(hipModuleGetFunction(&f, m, "k"));
	std::vector<int> a(n), b(n);
	for (int i = 0; i < n; i++) a[i] = i * 7919;
	int *da, *db, cnt = n;
	HIP(hipMalloc(&da, n * 4)); HIP(hipMalloc(&db, n * 4));
	HIP(hipMemcpy(da, a.data(), n * 4, hipMemcpyHostToDevice));
	void *args[] = { &da, &db, &cnt };
	HIP(hipModuleLaunchKernel(f, (n + 255) / 256, 1, 1, 256, 1, 1, 0, nullptr, args, nullptr));
	HIP(hipDeviceSynchronize());
	HIP(hipMemcpy(b.data(), db, n * 4, hipMemcpyDeviceToHost));
	int bad = 0;
	for (int i = 0; i < n; i++)
		if (b[i] != a[i] * 3 + i && bad++ < 4)
			printf("  [%d]: got %d, want %d\n", i, b[i], a[i] * 3 + i);
	printf("%d of %d wrong\n%s\n", bad, n, bad ? "FAIL" : "PASS");
	return bad != 0;
}
