/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Unwind tables registered at run time, as a JIT registers those of the
 * code it generates: libc's unwinder exports the registration
 * functions LLVM's JIT looks for (__unw_add_dynamic_fde and the
 * others), and an FDE or a whole .eh_frame section registered through
 * them is found for the addresses it covers, and no longer once
 * removed.  __register_frame takes either convention: one FDE (LLVM's
 * JIT, macOS) or a whole section (libgcc's, which other JITs use).
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <dlfcn.h>
#include <stdint.h>
#include <string.h>

#ifdef HAVE_LLVM_UNWIND
#include <unwind.h>

#if defined(__x86_64__)
#define	RA_REG	16
#elif defined(__i386__)
#define	RA_REG	8
#elif defined(__aarch64__)
#define	RA_REG	30
#endif

/* Code is never run: an address range for the FDE to cover. */
static char code[256];

/* One CIE, one FDE for code[], a terminator. */
static union {
	uint32_t align;
	unsigned char b[128];
} eh_frame;
static size_t fde_off;

static size_t
put(size_t off, const void *p, size_t n)
{
	memcpy(eh_frame.b + off, p, n);
	return off + n;
}

static size_t
put32(size_t off, uint32_t v)
{
	return put(off, &v, sizeof(v));
}

static void
build(void)
{
	static const unsigned char cie_body[] = {
		1,			/* version */
		'z', 'R', 0,		/* augmentation */
		1,			/* code alignment */
		0x78,			/* data alignment, -8 */
		RA_REG,			/* return address register */
		1,			/* augmentation data length */
		0x00,			/* FDE pointers: DW_EH_PE_absptr */
	};
	const uintptr_t begin = (uintptr_t)code, range = sizeof(code);
	size_t off, len;

	memset(&eh_frame, 0, sizeof(eh_frame));

	/* CIE: length, id 0, body, padded with DW_CFA_nop. */
	len = 4 + sizeof(cie_body);
	len = (len + 3) & ~(size_t)3;
	off = put32(0, (uint32_t)len);
	off = put32(off, 0);
	put(off, cie_body, sizeof(cie_body));
	off = 4 + len;

	/* FDE: length, CIE pointer, begin, range, no augmentation data. */
	fde_off = off;
	len = 4 + 2 * sizeof(uintptr_t) + 1;
	len = (len + 3) & ~(size_t)3;
	off = put32(off, (uint32_t)len);
	off = put32(off, (uint32_t)(off - 0));	/* back to the CIE at 0 */
	off = put(off, &begin, sizeof(begin));
	off = put(off, &range, sizeof(range));
	/* augmentation data length 0, then nops: already zero */
	off = fde_off + 4 + len;

	put32(off, 0);				/* terminator */
}

static const void *
find(const void *pc)
{
	struct dwarf_eh_bases bases;

	return _Unwind_Find_FDE(pc, &bases);
}

static void *
need(const char *name)
{
	void *f = dlsym(RTLD_DEFAULT, name);

	ATF_REQUIRE_MSG(f != NULL, "%s not exported: %s", name, dlerror());
	return f;
}
#endif

ATF_TC(unwind_dynamic_fde);
ATF_TC_HEAD(unwind_dynamic_fde, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An FDE registered at run time is found, and not once removed");
}
ATF_TC_BODY(unwind_dynamic_fde, tc)
{
#ifdef HAVE_LLVM_UNWIND
	void (*add)(uintptr_t), (*rm)(uintptr_t);
	const void *fde;

	add = (void (*)(uintptr_t))need("__unw_add_dynamic_fde");
	rm = (void (*)(uintptr_t))need("__unw_remove_dynamic_fde");
	build();
	fde = eh_frame.b + fde_off;

	ATF_REQUIRE(find(code + 10) == NULL);
	(*add)((uintptr_t)fde);
	ATF_CHECK_EQ(find(code + 10), fde);
	ATF_CHECK_EQ(find(code + sizeof(code) - 1), fde);
	ATF_CHECK(find(code + sizeof(code)) != fde);
	(*rm)((uintptr_t)fde);
	ATF_CHECK(find(code + 10) == NULL);

	/* __register_frame: the same convention, one FDE. */
	__register_frame(fde);
	ATF_CHECK_EQ(find(code + 10), fde);
	__deregister_frame(fde);
	ATF_CHECK(find(code + 10) == NULL);
#else
	atf_tc_skip("libc's unwinder is not LLVM's libunwind");
#endif
}

ATF_TC(unwind_dynamic_section);
ATF_TC_HEAD(unwind_dynamic_section, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A whole .eh_frame section registered at run time is found, "
	    "and not once removed");
}
ATF_TC_BODY(unwind_dynamic_section, tc)
{
#ifdef HAVE_LLVM_UNWIND
	void (*add)(uintptr_t), (*rm)(uintptr_t);

	add = (void (*)(uintptr_t))
	    need("__unw_add_dynamic_eh_frame_section");
	rm = (void (*)(uintptr_t))
	    need("__unw_remove_dynamic_eh_frame_section");
	build();

	ATF_REQUIRE(find(code + 10) == NULL);
	(*add)((uintptr_t)eh_frame.b);
	ATF_CHECK_EQ(find(code + 10), eh_frame.b + fde_off);
	(*rm)((uintptr_t)eh_frame.b);
	ATF_CHECK(find(code + 10) == NULL);
#else
	atf_tc_skip("libc's unwinder is not LLVM's libunwind");
#endif
}

ATF_TC(register_frame_section);
ATF_TC_HEAD(register_frame_section, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "__register_frame takes a whole .eh_frame section, as libgcc's "
	    "does, and __deregister_frame removes it");
}
ATF_TC_BODY(register_frame_section, tc)
{
#ifdef HAVE_LLVM_UNWIND
	build();

	ATF_REQUIRE(find(code + 10) == NULL);
	__register_frame(eh_frame.b);
	ATF_CHECK_EQ(find(code + 10), eh_frame.b + fde_off);
	ATF_CHECK_EQ(find(code + sizeof(code) - 1), eh_frame.b + fde_off);
	__deregister_frame(eh_frame.b);
	ATF_CHECK(find(code + 10) == NULL);

	/* An empty section: nothing registered, nothing found. */
	memset(&eh_frame, 0, sizeof(eh_frame));
	__register_frame(eh_frame.b);
	ATF_CHECK(find(code + 10) == NULL);
	__deregister_frame(eh_frame.b);
#else
	atf_tc_skip("libc's unwinder is not LLVM's libunwind");
#endif
}

/*
 * What a library that was built with the unwinder in libgcc_s refers to.
 */
#ifdef HAVE_LLVM_UNWIND
static const struct {
	const char *name, *version;
} gccs[] = {
	{ "_Unwind_DeleteException",		"GCC_3.0" },
	{ "_Unwind_Find_FDE",			"GCC_3.0" },
	{ "_Unwind_ForcedUnwind",		"GCC_3.0" },
	{ "_Unwind_GetDataRelBase",		"GCC_3.0" },
	{ "_Unwind_GetGR",			"GCC_3.0" },
	{ "_Unwind_GetIP",			"GCC_3.0" },
	{ "_Unwind_GetLanguageSpecificData",	"GCC_3.0" },
	{ "_Unwind_GetRegionStart",		"GCC_3.0" },
	{ "_Unwind_GetTextRelBase",		"GCC_3.0" },
	{ "_Unwind_RaiseException",		"GCC_3.0" },
	{ "_Unwind_Resume",			"GCC_3.0" },
	{ "_Unwind_SetGR",			"GCC_3.0" },
	{ "_Unwind_SetIP",			"GCC_3.0" },
	{ "__deregister_frame",			"GCC_3.0" },
	{ "__deregister_frame_info",		"GCC_3.0" },
	{ "__deregister_frame_info_bases",	"GCC_3.0" },
	{ "__register_frame",			"GCC_3.0" },
	{ "__register_frame_info",		"GCC_3.0" },
	{ "__register_frame_info_bases",	"GCC_3.0" },
	{ "__register_frame_info_table",	"GCC_3.0" },
	{ "__register_frame_info_table_bases",	"GCC_3.0" },
	{ "__register_frame_table",		"GCC_3.0" },
	{ "_Unwind_Backtrace",			"GCC_3.3" },
	{ "_Unwind_FindEnclosingFunction",	"GCC_3.3" },
	{ "_Unwind_GetCFA",			"GCC_3.3" },
	{ "_Unwind_Resume_or_Rethrow",		"GCC_3.3" },
	{ "__gcc_personality_v0",		"GCC_3.3.1" },
	{ "_Unwind_GetIPInfo",			"GCC_4.2.0" },
};

struct frames {
	uintptr_t (*getip)(struct _Unwind_Context *);
	uintptr_t ip[64];
	size_t n;
};

static _Unwind_Reason_Code
frame(struct _Unwind_Context *ctx, void *cookie)
{
	struct frames *f = cookie;

	if (f->n < __arraycount(f->ip))
		f->ip[f->n++] = (*f->getip)(ctx);
	return _URC_NO_REASON;
}
#endif

ATF_TC(libgcc_s_versions);
ATF_TC_HEAD(libgcc_s_versions, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "libgcc_s has the unwinder's functions under GCC's versions, "
	    "and they lead to libc's");
	/* A function that finds itself instead of libc's never returns. */
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(libgcc_s_versions, tc)
{
#ifdef HAVE_LLVM_UNWIND
	_Unwind_Reason_Code (*backtrace)(_Unwind_Trace_Fn, void *);
	static struct frames want, got;
	void *h;
	size_t i;

	h = dlopen("libgcc_s.so.1", RTLD_LAZY);
	ATF_REQUIRE_MSG(h != NULL, "%s", dlerror());
	for (i = 0; i < __arraycount(gccs); i++) {
		ATF_CHECK_MSG(dlvsym(h, gccs[i].name, gccs[i].version) != NULL,
		    "%s@%s: %s", gccs[i].name, gccs[i].version, dlerror());
	}

	want.getip = (uintptr_t (*)(struct _Unwind_Context *))_Unwind_GetIP;
	got.getip = (uintptr_t (*)(struct _Unwind_Context *))
	    dlvsym(h, "_Unwind_GetIP", "GCC_3.0");
	backtrace = (_Unwind_Reason_Code (*)(_Unwind_Trace_Fn, void *))
	    dlvsym(h, "_Unwind_Backtrace", "GCC_3.3");
	ATF_REQUIRE(got.getip != NULL);
	ATF_REQUIRE(backtrace != NULL);

	/* The same frames, except for the two places of the calls. */
	ATF_CHECK_EQ(_Unwind_Backtrace(frame, &want), _URC_END_OF_STACK);
	ATF_CHECK_EQ((*backtrace)(frame, &got), _URC_END_OF_STACK);
	ATF_REQUIRE(want.n > 1);
	ATF_REQUIRE_EQ(got.n, want.n);
	for (i = 1; i < want.n; i++)
		ATF_CHECK_EQ(got.ip[i], want.ip[i]);
#else
	atf_tc_skip("libc's unwinder is not LLVM's libunwind");
#endif
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, unwind_dynamic_fde);
	ATF_TP_ADD_TC(tp, unwind_dynamic_section);
	ATF_TP_ADD_TC(tp, register_frame_section);
	ATF_TP_ADD_TC(tp, libgcc_s_versions);
	return atf_no_error();
}
