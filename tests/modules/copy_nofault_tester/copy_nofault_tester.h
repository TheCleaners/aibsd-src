/*	$NetBSD$	*/

/*
 * What the test program asks of the copy_nofault_tester module and
 * what it gets back, through kern.copy_nofault_tester.op: written,
 * the request is carried out in the writer's address space; read, it
 * gives the outcome of the last one.
 */

#ifndef _TESTS_MODULES_COPY_NOFAULT_TESTER_H_
#define	_TESTS_MODULES_COPY_NOFAULT_TESTER_H_

#include <sys/types.h>

#define	CNT_IN		1	/* copyin() */
#define	CNT_OUT		2	/* copyout() */
#define	CNT_IN_NOFAULT	3	/* copyin_nofault() */
#define	CNT_OUT_NOFAULT	4	/* copyout_nofault() */
#define	CNT_SPIN	0x100	/* or'ed in: with a spin mutex held */
#define	CNT_SWITCHED	0x200	/* or'ed in: as after being switched in,
				   with the address space still to load */

#define	CNT_MAXLEN	65536

struct cnt_op {
	/* the request */
	uint64_t	co_op;
	uint64_t	co_addr;	/* in the caller's address space */
	uint64_t	co_len;
	uint64_t	co_fill;	/* the byte that is copied out */
	/* the outcome */
	uint64_t	co_done;	/* requests carried out so far */
	uint64_t	co_sum;		/* sum of the bytes copied in */
	int32_t		co_error;	/* what the copy returned */
	int32_t		co_flagged;	/* LWP left marked as not to fault */
};

#endif /* _TESTS_MODULES_COPY_NOFAULT_TESTER_H_ */
