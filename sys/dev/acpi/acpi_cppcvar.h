/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _DEV_ACPI_ACPI_CPPCVAR_H_
#define _DEV_ACPI_ACPI_CPPCVAR_H_

struct cpufreq_domain;

/*
 * What the port gives the driver.  A _CPC register in "functional
 * fixed hardware" is the processor's own: only the port knows how to
 * reach it, and only from that processor.
 */
struct acpicppc_md {
	/* Called on the CPU the register belongs to.  */
	ACPI_STATUS	(*cm_ffh_read)(const ACPI_GENERIC_ADDRESS *,
			    uint64_t *);
	ACPI_STATUS	(*cm_ffh_write)(const ACPI_GENERIC_ADDRESS *,
			    uint64_t);
	/* The rate at the nominal level, kHz, where _CPC does not say. */
	u_int		(*cm_nominal_khz)(struct cpu_info *);
	/*
	 * The highest level the CPU reaches, given the one it reports
	 * and whether the machine's CPUs report different ones: some
	 * processors rank their cores there instead.
	 */
	uint32_t	(*cm_highest)(struct cpu_info *, uint32_t, bool);
	/* The driver governs this machine's CPUs from here on.  */
	void		(*cm_taken)(void);
};

struct cppc_softc {
	device_t		sc_dev;
	struct cpu_info	*	sc_cpuinfo;
	ACPI_HANDLE		sc_handle;
	ACPI_OBJECT *		sc_cpc;
	u_int			sc_ncpc;
	const struct acpicppc_md *sc_md;

	/* machdep.cpufreq.cpuN: the older names for setting the level.  */
	char *			sc_available;
	int			sc_node_target;
	int			sc_node_current;
	ACPI_INTEGER		sc_max_target;
	ACPI_INTEGER		sc_min_target;
	u_int			sc_freq_range;
	u_int			sc_perf_range;

	/*
	 * A clock domain: the platform chooses the level itself within
	 * a range given to it (sc_auto), or the level is the domain's
	 * rate, set from here (sc_desired).
	 */
	bool			sc_auto;
	bool			sc_desired;
	bool			sc_psd;		/* _PSD: the two below hold */
	uint32_t		sc_psd_domain;
	uint32_t		sc_psd_type;
	uint32_t		sc_level;	/* sc_desired: last asked for */
	bool			sc_oncpu;	/* registers reached on the CPU */
	bool			sc_started;
	bool			sc_ok;
	const char *		sc_why;		/* !sc_ok: what failed */
	bool			sc_counters;
	bool			sc_written;	/* sc_lo, sc_hi, sc_pref hold */
	struct cpufreq_domain *	sc_suspended;	/* told of the suspend */
	uint32_t		sc_lowest;	/* levels */
	uint32_t		sc_nonlinear;
	uint32_t		sc_nominal;
	uint32_t		sc_highest;
	uint32_t		sc_reported;	/* highest as the CPU has it */
	uint32_t		sc_guaranteed;
	uint32_t		sc_reference;
	u_int			sc_nominal_khz;
	bool			sc_nominal_said;	/* by _CPC */
	u_int			sc_domain;	/* index into cppc_domains */
	uint32_t		sc_lo, sc_hi, sc_pref;	/* last written */
	uint64_t		sc_ref, sc_del;	/* the counters last read */
	u_int			sc_khz;		/* the rate since then */
};

bool	acpicppc_attached(struct cpu_info *);
void	acpicppc_attach_common(device_t, struct cpu_info *, ACPI_HANDLE,
	    const struct acpicppc_md *);

#endif /* !_DEV_ACPI_ACPI_CPPCVAR_H_ */
