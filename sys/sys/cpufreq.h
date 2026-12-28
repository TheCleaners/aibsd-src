/*	$NetBSD: cpufreq.h,v 1.5 2011/10/27 05:13:04 jruoho Exp $ */

/*-
 * Copyright (c) 2011 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jukka Ruohonen.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#ifndef	_SYS_CPUFREQ_H_
#define	_SYS_CPUFREQ_H_

#ifndef _KERNEL
#include <stdbool.h>
#endif

#ifdef _KERNEL
#ifndef _SYS_XCALL_H_
#include <sys/xcall.h>
#endif
#endif

#define CPUFREQ_NAME_MAX	 16
#define CPUFREQ_STATE_MAX	 32
#define CPUFREQ_LATENCY_MAX	 UINT32_MAX

#define CPUFREQ_STATE_ENABLED	 UINT32_MAX
#define CPUFREQ_STATE_DISABLED	 UINT32_MAX - 1

struct cpufreq_state {
	uint32_t		 cfs_freq;	  /* MHz  */
	uint32_t		 cfs_power;	  /* mW   */
	uint32_t		 cfs_latency;	  /* usec */
	uint32_t		 cfs_index;
	uint32_t		 cfs_reserved[5];
};

struct cpufreq {
	char			 cf_name[CPUFREQ_NAME_MAX];
	uint32_t		 cf_state_count;
	uint32_t		 cf_state_target;
	uint32_t		 cf_state_current;
	uint32_t		 cf_reserved[5];
	u_int			 cf_index;

#ifdef _KERNEL
	bool			 cf_mp;
	bool			 cf_init;
	void			*cf_cookie;
	xcfunc_t		 cf_get_freq;
	xcfunc_t		 cf_set_freq;
	uint32_t		 cf_state_saved;
	struct cpufreq_state	 cf_state[CPUFREQ_STATE_MAX];
#endif	/* _KERNEL */
};

#ifdef _KERNEL
void		cpufreq_init(void);
int		cpufreq_register(struct cpufreq *);
void		cpufreq_deregister(void);
void		cpufreq_suspend(struct cpu_info *);
void		cpufreq_resume(struct cpu_info *);
uint32_t	cpufreq_get(struct cpu_info *);
int		cpufreq_get_backend(struct cpufreq *);
int		cpufreq_get_state(uint32_t, struct cpufreq_state *);
int		cpufreq_get_state_index(uint32_t, struct cpufreq_state *);
void		cpufreq_set(struct cpu_info *, uint32_t);
void		cpufreq_set_all(uint32_t);

/*
 * Clock domains: CPUs that share a clock, the rates it can run at,
 * and the one place that decides which (kern_cpufreq.c).  Rates are
 * in kHz.  The interface above is one backend without a policy.
 */
struct cpufreq_domain;
struct cpufreq_req;
struct bintime;
struct cpufreq_cpu;
struct kcpuset;
struct lwp;

struct cpufreq_attach_args {
	const char	*ca_name;	/* sysctl kern.cpufreq.<name> */
	const struct kcpuset *ca_cpus;	/* NULL: every CPU */
	const u_int	*ca_rates;	/* ascending, at least one */
	u_int		ca_nrates;
	u_int		ca_current;	/* the rate now, one of them */
	/* Set the rate.  Called by the domain's thread only; may sleep. */
	int		(*ca_set)(void *, u_int);
	/*
	 * Hardware that follows the load itself gives ca_range and no
	 * ca_set: the lowest and the highest rate it may choose, kHz,
	 * and what to prefer between them (CPUFREQ_PREF_*).  ca_rates
	 * then holds its lowest and highest rate, ca_current is not
	 * used, and the load is not measured.  Called by the domain's
	 * thread only; may sleep.
	 */
	int		(*ca_range)(void *, u_int, u_int, u_int);
	/* Optional: the rate now, kHz.  May sleep. */
	u_int		(*ca_get)(void *);
	void		*ca_cookie;
	/*
	 * Optional: the highest rate that the CPUs can hold for any length
	 * of time, kHz, where there are higher ones that they cannot.
	 * 0: not known, or no such difference.  Never a guess.
	 */
	u_int		ca_sustained;
};

#define	CPUFREQ_PREF_PERFORMANCE	0
#define	CPUFREQ_PREF_BALANCED		128
#define	CPUFREQ_PREF_SAVING		255

#define	CPUFREQ_REQ_MIN		0	/* not below */
#define	CPUFREQ_REQ_MAX		1	/* not above */
/*
 * Or'ed in: the request passes on what the firmware asks for.  The
 * administrator can have these ignored (kern.cpufreq.<name>.firmware).
 */
#define	CPUFREQ_REQ_FIRMWARE	0x10

#define	CPUFREQ_POLICY_AUTO	0	/* the rate follows the load */
#define	CPUFREQ_POLICY_FIXED	1	/* the rate last given */
#define	CPUFREQ_POLICY_MAX	2
#define	CPUFREQ_POLICY_MIN	3

struct cpufreq_domain *
		cpufreq_domain_register(const struct cpufreq_attach_args *);
void		cpufreq_domain_unregister(struct cpufreq_domain *);
struct cpufreq_domain *
		cpufreq_domain_of(struct cpu_info *);
void		cpufreq_domain_policy(struct cpufreq_domain *, int, u_int);
u_int		cpufreq_domain_rate(struct cpufreq_domain *);
/* ca_sustained is another now.  Not from a function of the driver's own. */
void		cpufreq_domain_sustained(struct cpufreq_domain *, u_int);
/*
 * From the power handlers of each device of the domain's driver: the
 * device loses its state, and has it back.  Between the two nothing
 * calls ca_set, ca_range or ca_get; after the last resume the rate or
 * range is handed down again.
 */
void		cpufreq_domain_suspend(struct cpufreq_domain *);
void		cpufreq_domain_resume(struct cpufreq_domain *);

struct cpufreq_req *
		cpufreq_req_add(struct cpufreq_domain *, int, u_int,
		    const char *);
struct cpufreq_req *
		cpufreq_req_add_cpu(struct cpu_info *, int, u_int,
		    const char *);
void		cpufreq_req_update(struct cpufreq_req *, u_int);
void		cpufreq_req_remove(struct cpufreq_req *);

/*
 * A CPU's temperature sensor.  cs_read is called on that CPU by its tick,
 * at IPL_SCHED, while it is busy: the temperature in mK and the mean rate
 * since the last call in kHz (0: not known).  False: no valid reading.
 */
struct cpufreq_sensor {
	u_int		cs_limit;	/* mK: the hardware protects itself */
	bool		(*cs_read)(void *, u_int *, u_int *);
	void		*cs_cookie;
};
void		cpufreq_sensor_attach(struct cpu_info *,
		    const struct cpufreq_sensor *);
void		cpufreq_sensor_detach(struct cpu_info *);

void		cpufreq_tick(struct cpu_info *, bool);
void		cpufreq_idle_done(struct lwp *, const struct bintime *);
extern struct cpufreq_cpu *cpufreq_cpus;
#endif	/* _KERNEL */

#endif /* _SYS_CPUFREQ_H_ */
