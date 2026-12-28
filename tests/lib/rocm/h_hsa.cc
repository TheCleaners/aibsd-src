/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * The HSA runtime alone, in steps that each say what they reached:
 * agents, a queue, a barrier packet, copies by the DMA engine.
 */
#include <hsa/hsa.h>
#include <hsa/hsa_ext_amd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static void check(hsa_status_t s, const char *what)
{
	if (s != HSA_STATUS_SUCCESS && s != HSA_STATUS_INFO_BREAK) {
		const char *m = "?";
		hsa_status_string(s, &m);
		printf("%s: %s (0x%x)\nFAIL\n", what, m, s);
		exit(1);
	}
	printf("ok %s\n", what);
}

static hsa_agent_t cpu, gpu;
static bool havecpu, havegpu;
static hsa_amd_memory_pool_t sys, vram;
static bool havesys, havevram;

static hsa_status_t agent_cb(hsa_agent_t a, void *)
{
	hsa_device_type_t t;
	char name[64] = "";
	hsa_agent_get_info(a, HSA_AGENT_INFO_DEVICE, &t);
	hsa_agent_get_info(a, HSA_AGENT_INFO_NAME, name);
	printf("  agent %s%s\n", name, t == HSA_DEVICE_TYPE_GPU ? " (GPU)" : "");
	if (t == HSA_DEVICE_TYPE_CPU && !havecpu) { cpu = a; havecpu = true; }
	if (t == HSA_DEVICE_TYPE_GPU && !havegpu) { gpu = a; havegpu = true; }
	return HSA_STATUS_SUCCESS;
}

static hsa_status_t pool_cb(hsa_amd_memory_pool_t p, void *arg)
{
	hsa_amd_segment_t seg;
	bool alloc = false;
	uint32_t fl = 0;
	size_t size = 0;
	hsa_amd_memory_pool_get_info(p, HSA_AMD_MEMORY_POOL_INFO_SEGMENT, &seg);
	if (seg != HSA_AMD_SEGMENT_GLOBAL)
		return HSA_STATUS_SUCCESS;
	hsa_amd_memory_pool_get_info(p, HSA_AMD_MEMORY_POOL_INFO_RUNTIME_ALLOC_ALLOWED, &alloc);
	hsa_amd_memory_pool_get_info(p, HSA_AMD_MEMORY_POOL_INFO_GLOBAL_FLAGS, &fl);
	hsa_amd_memory_pool_get_info(p, HSA_AMD_MEMORY_POOL_INFO_SIZE, &size);
	printf("  %s pool: %zu MB, flags 0x%x%s\n", arg ? "GPU" : "CPU",
	    size >> 20, fl, alloc ? "" : ", no allocation");
	if (!alloc)
		return HSA_STATUS_SUCCESS;
	if (!arg && !havesys && (fl & HSA_AMD_MEMORY_POOL_GLOBAL_FLAG_FINE_GRAINED)) { sys = p; havesys = true; }
	if (arg && !havevram && (fl & HSA_AMD_MEMORY_POOL_GLOBAL_FLAG_COARSE_GRAINED)) { vram = p; havevram = true; }
	return HSA_STATUS_SUCCESS;
}

static void queue_error(hsa_status_t s, hsa_queue_t *, void *)
{
	const char *m = "?";
	hsa_status_string(s, &m);
	printf("queue error: %s\nFAIL\n", m);
	fflush(stdout);
	_Exit(1);
}

/* Ten seconds, counted by the runtime. */
static void waitsig(hsa_signal_t s, const char *what)
{
	uint64_t f = 0;
	hsa_system_get_info(HSA_SYSTEM_INFO_TIMESTAMP_FREQUENCY, &f);
	hsa_signal_value_t v = hsa_signal_wait_scacquire(s, HSA_SIGNAL_CONDITION_LT, 1,
	    10 * f, HSA_WAIT_STATE_BLOCKED);
	if (v != 0) {
		printf("%s: signal is %ld after 10 s\nFAIL\n", what, (long)v);
		exit(1);
	}
	printf("ok %s\n", what);
}

int main()
{
	setvbuf(stdout, nullptr, _IOLBF, 0);
	check(hsa_init(), "hsa_init");
	check(hsa_iterate_agents(agent_cb, nullptr), "agents");
	if (!havecpu || !havegpu) {
		printf("no %s agent\nFAIL\n", havecpu ? "GPU" : "CPU");
		return 1;
	}
	check(hsa_amd_agent_iterate_memory_pools(cpu, pool_cb, nullptr), "CPU pools");
	check(hsa_amd_agent_iterate_memory_pools(gpu, pool_cb, &gpu), "GPU pools");
	if (!havesys || !havevram) {
		printf("no %s pool\nFAIL\n", havesys ? "GPU" : "CPU");
		return 1;
	}

	const size_t n = 4 << 20;
	uint32_t *a, *b;
	void *v;
	check(hsa_amd_memory_pool_allocate(sys, n, 0, (void **)&a), "host memory");
	check(hsa_amd_memory_pool_allocate(sys, n, 0, (void **)&b), "host memory 2");
	check(hsa_amd_memory_pool_allocate(vram, n, 0, &v), "GPU memory");
	check(hsa_amd_agents_allow_access(1, &gpu, nullptr, a), "GPU access");
	check(hsa_amd_agents_allow_access(1, &gpu, nullptr, b), "GPU access 2");
	for (size_t i = 0; i < n / 4; i++) {
		a[i] = (uint32_t)i * 2654435761u;
		b[i] = 0;
	}

	hsa_queue_t *q;
	check(hsa_queue_create(gpu, 1024, HSA_QUEUE_TYPE_SINGLE, queue_error, nullptr,
	    UINT32_MAX, UINT32_MAX, &q), "queue");
	hsa_signal_t s;
	check(hsa_signal_create(1, 0, nullptr, &s), "signal");
	uint64_t idx = hsa_queue_add_write_index_relaxed(q, 1);
	hsa_barrier_and_packet_t *p = (hsa_barrier_and_packet_t *)q->base_address + (idx & (q->size - 1));
	memset((char *)p + 4, 0, sizeof(*p) - 4);
	p->completion_signal = s;
	uint16_t h = (HSA_PACKET_TYPE_BARRIER_AND << HSA_PACKET_HEADER_TYPE) |
	    (1 << HSA_PACKET_HEADER_BARRIER) |
	    (HSA_FENCE_SCOPE_SYSTEM << HSA_PACKET_HEADER_SCACQUIRE_FENCE_SCOPE) |
	    (HSA_FENCE_SCOPE_SYSTEM << HSA_PACKET_HEADER_SCRELEASE_FENCE_SCOPE);
	__atomic_store_n((uint32_t *)p, h, __ATOMIC_RELEASE);
	hsa_signal_store_screlease(q->doorbell_signal, (hsa_signal_value_t)idx);
	waitsig(s, "barrier packet");

	hsa_signal_store_relaxed(s, 1);
	check(hsa_amd_memory_async_copy(v, gpu, a, cpu, n, 0, nullptr, s), "copy to GPU started");
	waitsig(s, "copy to GPU");
	hsa_signal_store_relaxed(s, 1);
	check(hsa_amd_memory_async_copy(b, cpu, v, gpu, n, 0, nullptr, s), "copy back started");
	waitsig(s, "copy back");

	size_t bad = 0;
	for (size_t i = 0; i < n / 4; i++)
		if (a[i] != b[i] && bad++ < 4)
			printf("  [%zu]: got %08x, want %08x\n", i, b[i], a[i]);
	printf("%zu of %zu words wrong\n", bad, n / 4);
	hsa_signal_destroy(s);
	check(hsa_queue_destroy(q), "queue destroy");
	check(hsa_amd_memory_pool_free(v), "free");
	check(hsa_shut_down(), "hsa_shut_down");
	puts(bad ? "FAIL" : "PASS");
	return bad != 0;
}
