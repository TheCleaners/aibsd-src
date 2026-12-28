/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Small HIP test: every result of the GPU is compared with the CPU's.
 * h_hip [-l] [test...]
 */
#include <hip/hip_runtime.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define CHECK(call) do {						\
	hipError_t e_ = (call);						\
	if (e_ != hipSuccess) {						\
		printf("  %s: %s (%d)\n", #call, hipGetErrorString(e_), e_); \
		return false;						\
	}								\
} while (0)

/* ---- kernels ---- */
__global__ void k_vadd(const int *a, const int *b, int *c, size_t n)
{
	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (i < n)
		c[i] = a[i] + b[i];
}

/* fma, sqrt and division are exact by definition: no tolerance. */
__host__ __device__ static inline float fexact(float x, float y)
{
	return sqrtf(fabsf(fmaf(x, y, 1.5f))) / fmaf(y, y, 1.0f);
}

__global__ void k_float(const float *x, const float *y, float *z, size_t n)
{
	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (i < n)
		z[i] = fexact(x[i], y[i]);
}

/* From the device library (ocml): compared within a few ulp. */
__global__ void k_math(const float *x, float *s, float *e, size_t n)
{
	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (i < n) {
		s[i] = sinf(x[i]);
		e[i] = expf(x[i]);
	}
}

__global__ void k_double(const double *x, double *z, size_t n)
{
	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (i < n)
		z[i] = fma(x[i], x[i], -2.0) * 0.125;
}

/* Local memory and barriers: reverse every block of 256. */
__global__ void k_shared(const uint32_t *in, uint32_t *out)
{
	__shared__ uint32_t t[256];
	size_t base = blockIdx.x * (size_t)256;

	t[threadIdx.x] = in[base + threadIdx.x];
	__syncthreads();
	out[base + threadIdx.x] = t[255 - threadIdx.x] ^ blockIdx.x;
}

__global__ void k_atomic(const uint32_t *in, uint32_t *hist, uint64_t *sum, size_t n)
{
	size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
	if (i < n) {
		atomicAdd(&hist[in[i] & 63], 1u);
		atomicAdd((unsigned long long *)sum, (unsigned long long)in[i]);
	}
}

/* ---- helpers ---- */
static uint32_t seed;
static uint32_t rnd() { return seed = seed * 1664525u + 1013904223u, seed ^ (seed >> 15); }
static float rndf() { return (float)(int32_t)rnd() / 268435456.0f; }	/* -8..8 */

template <class T> struct dev {
	T *p = nullptr;
	~dev() { if (p) (void)hipFree(p); }
	hipError_t alloc(size_t n) { return hipMalloc((void **)&p, n * sizeof(T)); }
	operator T *() { return p; }
};

static dim3 blocks(size_t n) { return dim3((uint32_t)((n + 255) / 256)); }

template <class T> static bool
same(const char *what, const T *got, const T *want, size_t n)
{
	size_t bad = 0;
	for (size_t i = 0; i < n; i++)
		if (memcmp(&got[i], &want[i], sizeof(T)) != 0 && bad++ < 4)
			printf("  %s[%zu]: got %.9g, want %.9g\n", what, i,
			    (double)got[i], (double)want[i]);
	if (bad)
		printf("  %s: %zu of %zu wrong\n", what, bad, n);
	return bad == 0;
}

/* ---- tests ---- */
static bool copy_size(size_t n)
{
	std::vector<uint32_t> a(n), b(n, 0xdeadbeefu);
	dev<uint32_t> d, e;
	for (auto &x : a) x = rnd();
	CHECK(d.alloc(n));
	CHECK(e.alloc(n));
	CHECK(hipMemcpy(d, a.data(), n * 4, hipMemcpyHostToDevice));
	CHECK(hipMemcpy(e, d, n * 4, hipMemcpyDeviceToDevice));
	CHECK(hipMemcpy(b.data(), e, n * 4, hipMemcpyDeviceToHost));
	return same("copy", b.data(), a.data(), n);
}

/* No kernel of ours. The sizes cross the small, staging and pinning limits. */
static bool t_copy()
{
	bool ok = true;
	for (size_t n : { (size_t)1, (size_t)1000, (size_t)16384, (size_t)300001,
	    (size_t)4 << 20, ((size_t)9 << 20) + 3 }) {
		bool r = copy_size(n);
		if (!r)
			printf("  with %zu bytes\n", n * 4);
		ok &= r;
	}
	return ok;
}

static bool t_memset()
{
	const size_t n = 100003;
	std::vector<uint8_t> b(n), w(n, 0xa5);
	dev<uint8_t> d;
	CHECK(d.alloc(n));
	CHECK(hipMemset(d, 0xa5, n));
	CHECK(hipMemcpy(b.data(), d, n, hipMemcpyDeviceToHost));
	return same("memset", b.data(), w.data(), n);
}

static bool t_vadd()
{
	const size_t n = 1000003;
	std::vector<int> a(n), b(n), c(n), w(n);
	dev<int> da, db, dc;
	for (size_t i = 0; i < n; i++) {
		a[i] = (int)(rnd() >> 2);
		b[i] = (int)(rnd() >> 2);
		w[i] = a[i] + b[i];
	}
	CHECK(da.alloc(n)); CHECK(db.alloc(n)); CHECK(dc.alloc(n));
	CHECK(hipMemcpy(da, a.data(), n * 4, hipMemcpyHostToDevice));
	CHECK(hipMemcpy(db, b.data(), n * 4, hipMemcpyHostToDevice));
	k_vadd<<<blocks(n), 256>>>(da, db, dc, n);
	CHECK(hipGetLastError());
	CHECK(hipDeviceSynchronize());
	CHECK(hipMemcpy(c.data(), dc, n * 4, hipMemcpyDeviceToHost));
	return same("vadd", c.data(), w.data(), n);
}

static bool t_float()
{
	const size_t n = 1000003;
	std::vector<float> x(n), y(n), z(n), w(n);
	dev<float> dx, dy, dz;
	for (size_t i = 0; i < n; i++) {
		x[i] = rndf();
		y[i] = rndf();
		w[i] = fexact(x[i], y[i]);
	}
	CHECK(dx.alloc(n)); CHECK(dy.alloc(n)); CHECK(dz.alloc(n));
	CHECK(hipMemcpy(dx, x.data(), n * 4, hipMemcpyHostToDevice));
	CHECK(hipMemcpy(dy, y.data(), n * 4, hipMemcpyHostToDevice));
	k_float<<<blocks(n), 256>>>(dx, dy, dz, n);
	CHECK(hipGetLastError());
	CHECK(hipDeviceSynchronize());
	CHECK(hipMemcpy(z.data(), dz, n * 4, hipMemcpyDeviceToHost));
	return same("float", z.data(), w.data(), n);
}

static bool near(const char *what, const float *got, const float *in,
    double (*f)(double), size_t n)
{
	size_t bad = 0;
	double worst = 0;
	for (size_t i = 0; i < n; i++) {
		double w = f(in[i]);
		double ulp = std::ldexp(1.0, std::max(std::ilogb(w), -126) - 23);
		double err = std::fabs(got[i] - w) / ulp;
		if (!(err <= 4.0) && bad++ < 4)
			printf("  %s(%.9g): got %.9g, want %.9g\n", what,
			    in[i], got[i], w);
		if (err > worst) worst = err;
	}
	printf("  %s: largest error %.2f ulp (limit 4)\n", what, worst);
	return bad == 0;
}

static bool t_math()
{
	const size_t n = 200000;
	std::vector<float> x(n), s(n), e(n);
	dev<float> dx, ds, de;
	for (auto &v : x) v = rndf();
	CHECK(dx.alloc(n)); CHECK(ds.alloc(n)); CHECK(de.alloc(n));
	CHECK(hipMemcpy(dx, x.data(), n * 4, hipMemcpyHostToDevice));
	k_math<<<blocks(n), 256>>>(dx, ds, de, n);
	CHECK(hipGetLastError());
	CHECK(hipMemcpy(s.data(), ds, n * 4, hipMemcpyDeviceToHost));
	CHECK(hipMemcpy(e.data(), de, n * 4, hipMemcpyDeviceToHost));
	bool ok = near("sinf", s.data(), x.data(), [](double v) { return std::sin(v); }, n);
	return near("expf", e.data(), x.data(), [](double v) { return std::exp(v); }, n) && ok;
}

static bool t_double()
{
	const size_t n = 100001;
	std::vector<double> x(n), z(n), w(n);
	dev<double> dx, dz;
	for (size_t i = 0; i < n; i++) {
		x[i] = rndf() / 3.0;
		w[i] = std::fma(x[i], x[i], -2.0) * 0.125;
	}
	CHECK(dx.alloc(n)); CHECK(dz.alloc(n));
	CHECK(hipMemcpy(dx, x.data(), n * 8, hipMemcpyHostToDevice));
	k_double<<<blocks(n), 256>>>(dx, dz, n);
	CHECK(hipGetLastError());
	CHECK(hipMemcpy(z.data(), dz, n * 8, hipMemcpyDeviceToHost));
	return same("double", z.data(), w.data(), n);
}

static bool t_shared()
{
	const size_t nb = 2000, n = nb * 256;
	std::vector<uint32_t> a(n), b(n), w(n);
	dev<uint32_t> da, db;
	for (auto &x : a) x = rnd();
	for (size_t i = 0; i < n; i++)
		w[i] = a[(i & ~(size_t)255) + 255 - (i & 255)] ^ (uint32_t)(i / 256);
	CHECK(da.alloc(n)); CHECK(db.alloc(n));
	CHECK(hipMemcpy(da, a.data(), n * 4, hipMemcpyHostToDevice));
	k_shared<<<nb, 256>>>(da, db);
	CHECK(hipGetLastError());
	CHECK(hipMemcpy(b.data(), db, n * 4, hipMemcpyDeviceToHost));
	return same("shared", b.data(), w.data(), n);
}

static bool t_atomic()
{
	const size_t n = 1000000;
	std::vector<uint32_t> a(n), h(64), hw(64, 0);
	uint64_t s = 0, sw = 0;
	dev<uint32_t> da, dh;
	dev<uint64_t> ds;
	for (auto &x : a) { x = rnd(); hw[x & 63]++; sw += x; }
	CHECK(da.alloc(n)); CHECK(dh.alloc(64)); CHECK(ds.alloc(1));
	CHECK(hipMemset(dh, 0, 64 * 4));
	CHECK(hipMemset(ds, 0, 8));
	CHECK(hipMemcpy(da, a.data(), n * 4, hipMemcpyHostToDevice));
	k_atomic<<<blocks(n), 256>>>(da, dh, ds, n);
	CHECK(hipGetLastError());
	CHECK(hipMemcpy(h.data(), dh, 64 * 4, hipMemcpyDeviceToHost));
	CHECK(hipMemcpy(&s, ds, 8, hipMemcpyDeviceToHost));
	bool ok = same("histogram", h.data(), hw.data(), 64);
	return same("sum", &s, &sw, 1) && ok;
}

/* The GPU reads and writes host memory directly: no copies. */
static bool t_hostmem()
{
	const size_t n = 65536;
	int *a, *b, *c;
	bool ok;
	CHECK(hipHostMalloc((void **)&a, n * 4, 0));
	CHECK(hipHostMalloc((void **)&b, n * 4, 0));
	CHECK(hipHostMalloc((void **)&c, n * 4, 0));
	std::vector<int> w(n);
	for (size_t i = 0; i < n; i++) {
		a[i] = (int)(rnd() >> 2); b[i] = (int)(rnd() >> 2); c[i] = -1;
		w[i] = a[i] + b[i];
	}
	k_vadd<<<blocks(n), 256>>>(a, b, c, n);
	CHECK(hipGetLastError());
	CHECK(hipDeviceSynchronize());
	ok = same("hostmem", c, w.data(), n);
	CHECK(hipHostFree(a)); CHECK(hipHostFree(b)); CHECK(hipHostFree(c));
	return ok;
}

/* Many small dispatches in order: queue wrap, signals, kernel arguments. */
static bool t_many()
{
	const size_t n = 256;
	const int rounds = 20000;
	std::vector<int> a(n, 3), c(n, 0), w(n, 3 * rounds);
	dev<int> da, dc;
	CHECK(da.alloc(n)); CHECK(dc.alloc(n));
	CHECK(hipMemset(dc, 0, n * 4));
	CHECK(hipMemcpy(da, a.data(), n * 4, hipMemcpyHostToDevice));
	for (int i = 0; i < rounds; i++)
		k_vadd<<<1, 256>>>(da, dc, dc, n);
	CHECK(hipGetLastError());
	CHECK(hipDeviceSynchronize());
	CHECK(hipMemcpy(c.data(), dc, n * 4, hipMemcpyDeviceToHost));
	return same("many", c.data(), w.data(), n);
}

/* User memory cannot be pinned here: this has to fail with an error. */
static bool t_register()
{
	const size_t n = 1 << 20;
	void *p = nullptr;
	if (posix_memalign(&p, 4096, n) != 0)
		return false;
	hipError_t e = hipHostRegister(p, n, 0);
	printf("  hipHostRegister: %s (%s)\n", hipGetErrorString(e),
	    e == hipSuccess ? "pinning works" : "refused, as expected without userptr");
	if (e == hipSuccess) {
		int *d = nullptr;
		CHECK(hipHostGetDevicePointer((void **)&d, p, 0));
		std::vector<int> w(n / 4, 10);
		for (size_t i = 0; i < n / 4; i++) ((int *)p)[i] = 5;
		k_vadd<<<blocks(n / 4), 256>>>(d, d, d, n / 4);
		CHECK(hipGetLastError());
		CHECK(hipDeviceSynchronize());
		bool ok = same("register", (int *)p, w.data(), n / 4);
		CHECK(hipHostUnregister(p));
		free(p);
		return ok;
	}
	free(p);
	return true;
}

static const struct { const char *name; bool (*fn)(); } tests[] = {
	{ "memset", t_memset }, { "copy", t_copy }, { "vadd", t_vadd },
	{ "float", t_float }, { "math", t_math }, { "double", t_double },
	{ "shared", t_shared }, { "atomic", t_atomic }, { "hostmem", t_hostmem },
	{ "many", t_many }, { "register", t_register },
};

int main(int argc, char **argv)
{
	int n = 0, fails = 0, ran = 0;
	hipDeviceProp_t p;

	setvbuf(stdout, nullptr, _IOLBF, 0);
	if (argc > 1 && strcmp(argv[1], "-l") == 0) {
		for (auto &t : tests) puts(t.name);
		return 0;
	}
	hipError_t e = hipGetDeviceCount(&n);
	if (e != hipSuccess || n == 0) {
		printf("no HIP device: %s\nFAIL\n", hipGetErrorString(e));
		return 1;
	}
	e = hipGetDeviceProperties(&p, 0);
	if (e != hipSuccess) {
		printf("hipGetDeviceProperties: %s\nFAIL\n", hipGetErrorString(e));
		return 1;
	}
	printf("%d device(s); 0: %s, %s, %d compute units, %zu MB\n", n, p.name,
	    p.gcnArchName, p.multiProcessorCount, p.totalGlobalMem >> 20);
	for (auto &t : tests) {
		bool want = argc < 2;
		for (int i = 1; i < argc; i++)
			want |= strcmp(argv[i], t.name) == 0;
		if (!want)
			continue;
		seed = 12345;
		printf("%s ...\n", t.name);
		bool ok = t.fn();
		printf("%s %s\n", ok ? "PASS" : "FAIL", t.name);
		fails += !ok;
		ran++;
	}
	printf("%d run, %d failed\n%s\n", ran, fails, fails || !ran ? "FAIL" : "PASS");
	return fails || !ran;
}
