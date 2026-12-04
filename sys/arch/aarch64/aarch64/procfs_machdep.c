/* $NetBSD: procfs_machdep.c,v 1.6 2024/02/07 04:20:26 msaitoh Exp $ */

/*-
 * Copyright (c) 2020 Ryo Shimizu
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: procfs_machdep.c,v 1.6 2024/02/07 04:20:26 msaitoh Exp $");

#include <sys/param.h>
#include <sys/cpu.h>
#include <sys/exec_elf.h>
#include <sys/systm.h>

#include <miscfs/procfs/procfs.h>

#include <aarch64/armreg.h>
#include <aarch64/cpufunc.h>

/* use variables named 'buf', 'left', 'total' */
#define FORWARD_BUF(_len)					\
	do {							\
		total += _len;					\
		if (_len < left) {				\
			buf += _len;				\
			left -= _len;				\
		} else {					\
			buf += left;				\
			left = 0;				\
		}						\
	} while (0 /*CONSTCOND*/)

#define OUTPUT_BUF(fmt, args...)				\
	do {							\
		size_t l = snprintf(buf, left, fmt, ## args);	\
		FORWARD_BUF(l);					\
	} while (0/*CONSTCOND*/)

/* Names of the AT_HWCAP and AT_HWCAP2 bits, as Linux prints them. */
static const char * const hwcap_names[] = {
	"fp", "asimd", "evtstrm", "aes", "pmull", "sha1", "sha2", "crc32",
	"atomics", "fphp", "asimdhp", "cpuid", "asimdrdm", "jscvt", "fcma",
	"lrcpc", "dcpop", "sha3", "sm3", "sm4", "asimddp", "sha512", "sve",
	"asimdfhm", "dit", "uscat", "ilrcpc", "flagm", "ssbs", "sb", "paca",
	"pacg",
};
static const char * const hwcap2_names[] = {
	"dcpodp", "sve2", "sveaes", "svepmull", "svebitperm", "svesha3",
	"svesm4", "flagm2", "frint", "svei8mm", "svef32mm", "svef64mm",
	"svebf16", "i8mm", "bf16", "dgh", "rng", "bti",
};

/*
 * The features a process can use, the same words the auxiliary vector
 * carries, in Linux's order.
 */
static int
procfs_cpuinfo_features(struct cpu_info *ci, char *buf, int buflen)
{
	u_long hwcap, hwcap2;
	size_t left, total;
	u_int i;

	left = buflen;
	total = 0;

	cpu_elf_hwcap(64, &hwcap, &hwcap2);
	OUTPUT_BUF("Features\t:");
	for (i = 0; i < __arraycount(hwcap_names); i++)
		if (hwcap & (1UL << i))
			OUTPUT_BUF(" %s", hwcap_names[i]);
	for (i = 0; i < __arraycount(hwcap2_names); i++)
		if (hwcap2 & (1UL << i))
			OUTPUT_BUF(" %s", hwcap2_names[i]);
	OUTPUT_BUF("\n");

	return total;
}

int
procfs_getcpuinfstr(char *buf, size_t *lenp)
{
	struct cpu_info *ci;
	CPU_INFO_ITERATOR cii;
	size_t left, len, total;
	int ret = 0;

	left = *lenp;
	total = 0;

	for (CPU_INFO_FOREACH(cii, ci)) {
		OUTPUT_BUF("processor\t: %d\n", cii);

		len = procfs_cpuinfo_features(ci, buf, left);
		FORWARD_BUF(len);

		OUTPUT_BUF("CPU implementer\t: 0x%02lx\n",
		    __SHIFTOUT(ci->ci_id.ac_midr, CPU_ID_IMPLEMENTOR_MASK));
		OUTPUT_BUF("CPU architecture: 8\n");	/* ARMv8 */
		OUTPUT_BUF("CPU variant\t: 0x%lx\n",
		    __SHIFTOUT(ci->ci_id.ac_midr, CPU_ID_VARIANT_MASK));
		OUTPUT_BUF("CPU part\t: 0x%03lx\n",
		    __SHIFTOUT(ci->ci_id.ac_midr, CPU_ID_PARTNO_MASK));
		OUTPUT_BUF("CPU revision\t: %lu\n",
		    __SHIFTOUT(ci->ci_id.ac_midr, CPU_ID_REVISION_MASK));
		OUTPUT_BUF("\n");
	}

	/*
	 * Not enough buffer: ask for the output and snprintf's '\0'.
	 * Otherwise the length of the text alone, which is the file.
	 */
	if (total >= *lenp) {
		*lenp = total + 1;
		ret = -1;
	} else
		*lenp = total;
	return ret;
}
