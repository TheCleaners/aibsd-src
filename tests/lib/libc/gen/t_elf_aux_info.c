/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>
#include <sys/auxv.h>

#include <errno.h>
#include <unistd.h>

#include <atf-c.h>

ATF_TC(pagesz);
ATF_TC_HEAD(pagesz, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "AT_PAGESZ is the page size, through both interfaces");
}
ATF_TC_BODY(pagesz, tc)
{
	int pagesz = 0;

	ATF_REQUIRE_EQ(elf_aux_info(AT_PAGESZ, &pagesz, sizeof(pagesz)), 0);
	ATF_CHECK_EQ(pagesz, sysconf(_SC_PAGESIZE));
	errno = 0;
	ATF_CHECK_EQ(getauxval(AT_PAGESZ), (unsigned long)pagesz);
	ATF_CHECK_EQ(errno, 0);
}

ATF_TC(errors);
ATF_TC_HEAD(errors, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a wrong size is EINVAL, a missing entry ENOENT");
}
ATF_TC_BODY(errors, tc)
{
	unsigned long l;
	int i;

	ATF_CHECK_EQ(elf_aux_info(AT_PAGESZ, &i, 1), EINVAL);
	ATF_CHECK_EQ(elf_aux_info(AT_HWCAP, &l, 1), EINVAL);
	/* Where int and long differ in size, one is no stand-in for the other. */
	if (sizeof(l) != sizeof(i)) {
		ATF_CHECK_EQ(elf_aux_info(AT_PAGESZ, &l, sizeof(l)), EINVAL);
		ATF_CHECK_EQ(elf_aux_info(AT_HWCAP, &i, sizeof(i)), EINVAL);
	}
	ATF_CHECK_EQ(elf_aux_info(12345, &l, sizeof(l)), ENOENT);
	errno = 0;
	ATF_CHECK_EQ(getauxval(12345), 0);
	ATF_CHECK_EQ(errno, ENOENT);
}

ATF_TC(hwcap);
ATF_TC_HEAD(hwcap, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "AT_HWCAP describes the processor this test runs on");
}
ATF_TC_BODY(hwcap, tc)
{
	unsigned long hwcap = 0;

#if defined(__x86_64__) || defined(__i386__)
	unsigned int eax = 1, ebx, ecx = 0, edx;

	ATF_REQUIRE_EQ(elf_aux_info(AT_HWCAP, &hwcap, sizeof(hwcap)), 0);
	__asm volatile("cpuid" : "+a"(eax), "=b"(ebx), "+c"(ecx), "=d"(edx));
	ATF_CHECK_EQ_MSG(hwcap, edx, "AT_HWCAP %#lx, CPUID.1 %%edx %#x",
	    hwcap, edx);
#elif defined(__aarch64__)
	ATF_REQUIRE_EQ(elf_aux_info(AT_HWCAP, &hwcap, sizeof(hwcap)), 0);
	ATF_CHECK(hwcap & HWCAP_FP);
	ATF_CHECK(hwcap & HWCAP_ASIMD);
	/* Features the kernel does not support for processes. */
	ATF_CHECK((hwcap & HWCAP_SVE) == 0);
#elif defined(__arm__)
	ATF_REQUIRE_EQ(elf_aux_info(AT_HWCAP, &hwcap, sizeof(hwcap)), 0);
	ATF_CHECK(hwcap & HWCAP_HALF);
#if __ARM_ARCH >= 7
	ATF_CHECK(hwcap & HWCAP_THUMB);
#endif
#ifdef __ARM_FP
	ATF_CHECK(hwcap & HWCAP_VFP);
	/* VFPv4 implies VFPv3. */
	if (hwcap & HWCAP_VFPv4)
		ATF_CHECK(hwcap & HWCAP_VFPv3);
#endif
#else
	atf_tc_skip("no AT_HWCAP on this architecture yet");
#endif
	errno = 0;
	ATF_CHECK_EQ(getauxval(AT_HWCAP), hwcap);
	ATF_CHECK_EQ(errno, 0);

	/* AT_HWCAP2 is there whenever AT_HWCAP is, even when zero. */
	unsigned long hwcap2 = ~0UL;
	ATF_CHECK_EQ(elf_aux_info(AT_HWCAP2, &hwcap2, sizeof(hwcap2)), 0);
#if defined(__x86_64__) || defined(__i386__)
	ATF_CHECK_EQ(hwcap2, 0);
#endif
	errno = 0;
	ATF_CHECK_EQ(getauxval(AT_HWCAP2), hwcap2);
	ATF_CHECK_EQ(errno, 0);
}

ATF_TC(ids);
ATF_TC_HEAD(ids, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the credential entries match the process");
}
ATF_TC_BODY(ids, tc)
{
	int v;

	ATF_REQUIRE_EQ(elf_aux_info(AT_RUID, &v, sizeof(v)), 0);
	ATF_CHECK_EQ((uid_t)v, getuid());
	ATF_REQUIRE_EQ(elf_aux_info(AT_EUID, &v, sizeof(v)), 0);
	ATF_CHECK_EQ((uid_t)v, geteuid());
	ATF_REQUIRE_EQ(elf_aux_info(AT_RGID, &v, sizeof(v)), 0);
	ATF_CHECK_EQ((gid_t)v, getgid());
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, pagesz);
	ATF_TP_ADD_TC(tp, errors);
	ATF_TP_ADD_TC(tp, hwcap);
	ATF_TP_ADD_TC(tp, ids);

	return atf_no_error();
}
