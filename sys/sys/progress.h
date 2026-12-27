/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _SYS_PROGRESS_H_
#define _SYS_PROGRESS_H_

#include <sys/types.h>
#include <sys/stdbool.h>

/*
 * How far a program got, as the CPU counted it.  Only from the clock ticks
 * between which a CPU ran nothing else: the numbers belong together, but say
 * nothing about the whole time the program ran.
 */
struct progress {
	uint64_t	pg_ins;		/* instructions it completed */
	uint64_t	pg_act;		/* clock cycles that took */
	uint64_t	pg_ref;		/* the same time at a constant rate */
	/* The rest is 0 if the CPU doesn't count it. */
	uint64_t	pg_stall;	/* cycles it waited for data to load */
	uint64_t	pg_mem;		/* lines from memory or a far cache */
	uint64_t	pg_near;	/* and from its last level cache */
};

struct cpu_llc;

/*
 * What sched_home.c notes about a process.  Under p_lock.
 */
struct sched_fit {
	uint64_t	sf_first;	/* ticks when the program started */
	uint64_t	sf_scan;	/* ticks at the last look; no lock */
	uint64_t	sf_ins;		/* at the start of a window */
	uint64_t	sf_ref;
	uint64_t	sf_act;
	uint64_t	sf_load;
	uint64_t	sf_mem;
	uint64_t	sf_near;
	uint64_t	sf_cpu;		/* CPU time, 2^-32 s */
	uint64_t	sf_when;	/* that was then, 2^-32 s */
	uint64_t	sf_rate;	/* in the first window: speed */
	uint64_t	sf_work;	/* and work */
	uint64_t	sf_speed[2];	/* work in the last two scans */
	uint64_t	sf_noise;	/* squares of changes, see home_note() */
	uint64_t	sf_drift;	/* the same of those during trials */
	int64_t		sf_sum;		/* the gain in each trial */
	int64_t		sf_sum2;	/* the square of it */
	const struct cpu_llc *sf_here;	/* the groups compared last */
	const struct cpu_llc *sf_there;
	u_int		sf_look;	/* the scan sf_ins and so on are of */
	u_int		sf_speeds;	/* how many of sf_speed are good */
	u_int		sf_calm;	/* how many are in sf_noise */
	u_int		sf_rounds;	/* undecided trials */
	u_int		sf_stall;	/* time it waits for memory: HOME_ONE */
	u_int		sf_most;	/* the same if each line takes long */
	u_int		sf_rest;	/* sf_stall in the larger cache */
	int		sf_mean;	/* what it would gain, see home_guess() */
	u_int		sf_looks;	/* how many that is the mean of */
	int		sf_lead;	/* the same, but only of late */
	u_int		sf_until;	/* when to look again, or 0 */
	u_int		sf_stay;	/* ms: so long after the next guess */
	u_int		sf_doubts;	/* looks that didn't tell, of late */
	bool		sf_tried;	/* a trial brought it here */
	bool		sf_cold;	/* it was just moved */
	uint8_t		sf_told;	/* looks to compare with sf_mean */
	u_int		sf_weight;	/* CPU time in the first window */
	u_int		sf_away;	/* scans it wasn't at home */
	bool		sf_sure;	/* a trial has shown the home */
	bool		sf_seen;	/* it was known to gain, or guessed */
	u_int		sf_serial;	/* the trial all this is from */
	u_int		sf_wait;	/* seconds between trials */
	u_int		sf_void;	/* after one that said nothing */
	u_int		sf_next;	/* when the next one is due, or 0 */
	uint32_t	sf_key;		/* for the file of the program */
};

#ifdef _KERNEL
struct cpu_info;
struct lwp;
struct proc;

/* What the CPUs provide.  Both run on the CPU in question. */
struct progress_ops {
	void	(*po_enable)(void);
	void	(*po_read)(struct progress *);
	bool	po_mem;		/* pg_stall, pg_mem and pg_near are counted */
};

extern u_int progress_on;

void	progress_attach(const struct progress_ops *);
int	progress_start(void);
void	progress_clock(const struct cpu_info *, uint64_t *, uint64_t *);
bool	progress_memory(void);
void	progress_get(const struct lwp *, struct progress *);
void	progress_switch(struct cpu_info *, const struct lwp *);
void	progress_tick(struct cpu_info *);
void	progress_lwp_exit(struct proc *, struct lwp *);
#endif

#endif /* _SYS_PROGRESS_H_ */
