/* $NetBSD: timetc.h,v 1.9 2020/09/04 00:36:07 thorpej Exp $ */

/*-
 * ----------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <phk@FreeBSD.ORG> wrote this file.  As long as you retain this notice you
 * can do whatever you want with this stuff. If we meet some day, and you think
 * this stuff is worth it, you can buy me a beer in return.   Poul-Henning Kamp
 * ----------------------------------------------------------------------------
 *
 * $FreeBSD: src/sys/sys/timetc.h,v 1.58 2003/08/16 08:23:52 phk Exp $
 */

#ifndef _SYS_TIMETC_H_
#define	_SYS_TIMETC_H_

#if !defined(_KERNEL) && !defined(_KMEMUSER)
#error "no user-serviceable parts inside"
#endif

/*
 * max recommended timecounter name length
 *
 * it is not a functional limit but names longer
 * then that will not be controllable via
 * sysctl. see kern/kern_tc.c for the sysctl
 * implementation.
 */
#define MAX_TCNAMELEN	64

/*-
 * `struct timecounter' is the interface between the hardware which implements
 * a timecounter and the MI code which uses this to keep track of time.
 *
 * A timecounter is a binary counter which has two properties:
 *    * it runs at a fixed, known frequency.
 *    * it has sufficient bits to not roll over in less than approximately
 *      max(2 msec, 2/HZ seconds).  (The value 2 here is really 1 + delta,
 *      for some indeterminate value of delta.)
 */

struct timecounter;
struct timespec;
typedef u_int timecounter_get_t(struct timecounter *);
typedef uint64_t timecounter_get64_t(struct timecounter *);
typedef void timecounter_pps_t(struct timecounter *);

struct timecounter {
	timecounter_get_t	*tc_get_timecount;
		/*
		 * This function reads the counter.  It is not required to
		 * mask any unimplemented bits out, as long as they are
		 * constant.
		 */
	timecounter_pps_t	*tc_poll_pps;
		/*
		 * This function is optional.  It will be called whenever the
		 * timecounter is rewound, and is intended to check for PPS
		 * events.  Normal hardware does not need it but timecounters
		 * which latch PPS in hardware (like sys/pci/xrpu.c) do.
		 */
	u_int 			tc_counter_mask;
		/* This mask should mask off any unimplemented bits. */
	uint64_t		tc_frequency;
		/* Frequency of the counter in Hz. */
	const char		*tc_name;
		/* Name of the timecounter. */
	int			tc_quality;
		/*
		 * Used to determine if this timecounter is better than
		 * another timecounter higher means better.  Negative
		 * means "only use at explicit request".
		 */

	void			*tc_priv;
		/* Pointer to the timecounter's private parts. */
	struct timecounter	*tc_next;
		/* Pointer to the next timecounter. */
	timecounter_get64_t	*tc_get_timecount64;
		/*
		 * Optional: reads the counter at its full width, up to 64
		 * bits; then tc_counter_mask64 masks it and the time is
		 * read through this, tc_get_timecount only for code that
		 * wants the low 32 bits.  A counter that does not wrap
		 * for years lets the timecounter go that long without
		 * tc_windup(), so a CPU that does not tick need not wake
		 * to wind it up.
		 */
	uint64_t		tc_counter_mask64;
		/* The mask for tc_get_timecount64. */
	uint32_t		tc_user;
		/*
		 * Optional: how programs can read this counter by
		 * themselves, KUP_COUNTER_* in <sys/kuserpage.h>.  They
		 * must see the same values as tc_get_timecount(64).
		 */
};

#ifdef _KERNEL
extern struct timecounter *timecounter;

uint64_t tc_getfrequency(void);
void	tc_init(struct timecounter *tc);
int	tc_detach(struct timecounter *);
void	tc_setclock(const struct timespec *ts);
void	tc_ticktock(void);
void	tc_ticktock_n(u_int);
void	tc_windup_now(void);
bool	tc_retire(struct timecounter *);
void	tc_gonebad(struct timecounter *);

#ifdef SYSCTL_DECL
SYSCTL_DECL(_kern_timecounter);
#endif
#endif /* _KERNEL */

#endif /* !_SYS_TIMETC_H_ */
