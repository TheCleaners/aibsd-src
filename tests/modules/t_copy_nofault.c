/*	$NetBSD$	*/

/*
 * copyin_nofault(9) and copyout_nofault(9): copies that fail where a
 * page fault would have to be served.  The copy_nofault_tester module
 * makes them in this process's address space.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/mman.h>
#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "h_macros.h"
#include "copy_nofault_tester/copy_nofault_tester.h"

#define	MODULE_PATH	\
	"/usr/tests/modules/copy_nofault_tester/copy_nofault_tester.kmod"
#define	MODULE_NAME	"copy_nofault_tester"
#define	OPNODE		"kern.copy_nofault_tester.op"

static size_t pgsz;

static void
setup(void)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	int supported;
	size_t len = sizeof(supported);

	pgsz = (size_t)sysconf(_SC_PAGESIZE);
	/* Loaded already, maybe at boot (securelevel blocks loads later). */
	if (sysctlbyname("kern.copy_nofault_tester.supported", &supported,
		&len, NULL, 0) != 0) {
		if (modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
			atf_tc_skip("loading '%s' module failed: %s",
			    MODULE_NAME, strerror(errno));
		len = sizeof(supported);
		RL(sysctlbyname("kern.copy_nofault_tester.supported",
		    &supported, &len, NULL, 0));
	}
	if (!supported)
		atf_tc_skip("this port's copies always fault");
}

static void
cleanup(void)
{

	(void)modctl(MODCTL_UNLOAD, __UNCONST(MODULE_NAME));
}

/* Have the kernel make a copy; returns what the copy returned. */
static int
kcopy_op(int what, void *addr, size_t len, int fill, struct cnt_op *res)
{
	struct cnt_op op, before;
	size_t sz;

	sz = sizeof(before);
	RL(sysctlbyname(OPNODE, &before, &sz, NULL, 0));

	memset(&op, 0, sizeof(op));
	op.co_op = (uint64_t)what;
	op.co_addr = (uint64_t)(uintptr_t)addr;
	op.co_len = len;
	op.co_fill = (uint64_t)fill;
	RL(sysctlbyname(OPNODE, NULL, NULL, &op, sizeof(op)));

	sz = sizeof(*res);
	RL(sysctlbyname(OPNODE, res, &sz, NULL, 0));
	ATF_REQUIRE_EQ(sz, sizeof(*res));
	ATF_REQUIRE_EQ_MSG(res->co_done, before.co_done + 1,
	    "the request was not carried out");
	/* Whatever came of it, the thread faults as before afterwards. */
	ATF_CHECK_EQ(res->co_flagged, 0);
	return res->co_error;
}

/* Fresh memory that no page has been given to yet. */
static void *
untouched(size_t npages)
{
	void *p;

	p = mmap(NULL, npages * pgsz, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	return p;
}

/* Memory whose pages are there to stay, filled with a byte. */
static void *
resident(size_t npages, int fill)
{
	void *p = untouched(npages);

	memset(p, fill, npages * pgsz);
	RL(mlock(p, npages * pgsz));
	return p;
}

ATF_TC_WITH_CLEANUP(in_resident);
ATF_TC_HEAD(in_resident, tc)
{
	atf_tc_set_md_var(tc, "descr", "copyin_nofault copies from memory "
	    "that is mapped, also with a spin mutex held");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(in_resident, tc)
{
	struct cnt_op res;
	uint8_t *p;

	setup();
	p = resident(4, 3);
	p[5] = 10;
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, p, 4 * pgsz, 0, &res), 0);
	ATF_CHECK_EQ(res.co_sum, 3 * 4 * pgsz + 7);
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT | CNT_SPIN, p + 1, 100, 0,
	    &res), 0);
	ATF_CHECK_EQ(res.co_sum, 3 * 100 + 7);
	/* Nothing to copy is no fault. */
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, p, 0, 0, &res), 0);
}
ATF_TC_CLEANUP(in_resident, tc)
{
	cleanup();
}

ATF_TC_WITH_CLEANUP(switched_in);
ATF_TC_HEAD(switched_in, tc)
{
	atf_tc_set_md_var(tc, "descr", "While the address space of the "
	    "thread has still to be loaded after a switch, the copies copy "
	    "nothing, mapped memory or not, and leave the loading to the "
	    "copy that may sleep");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(switched_in, tc)
{
	struct cnt_op res;
	uint8_t *p;
	int can;
	size_t len = sizeof(can);

	setup();
	RL(sysctlbyname("kern.copy_nofault_tester.switched", &can, &len,
	    NULL, 0));
	if (!can)
		atf_tc_skip("no such state on this port");
	p = resident(1, 6);
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT | CNT_SPIN | CNT_SWITCHED, p,
	    16, 0, &res), EFAULT);
	ATF_CHECK_EQ(res.co_sum, 0);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT | CNT_SPIN | CNT_SWITCHED, p,
	    16, 9, &res), EFAULT);
	ATF_CHECK_EQ(p[0], 6);
	/* The request itself was read with a copy that loads it. */
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT | CNT_SPIN, p, 16, 0, &res), 0);
	ATF_CHECK_EQ(res.co_sum, 6 * 16);
}
ATF_TC_CLEANUP(switched_in, tc)
{
	cleanup();
}

ATF_TC_WITH_CLEANUP(in_untouched);
ATF_TC_HEAD(in_untouched, tc)
{
	atf_tc_set_md_var(tc, "descr", "copyin_nofault fails with EFAULT "
	    "on memory that has no page yet and leaves it so; copyin then "
	    "brings the page in and copyin_nofault succeeds");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(in_untouched, tc)
{
	struct cnt_op res;
	uint8_t *p;
	char vec;

	setup();
	p = untouched(2);
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, p, 64, 0, &res), EFAULT);
	/* It was not served on the quiet: the same again. */
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, p, 64, 0, &res), EFAULT);
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT | CNT_SPIN, p, 64, 0, &res),
	    EFAULT);
	RL(mincore(p, pgsz, &vec));
	ATF_CHECK_EQ_MSG(vec & 1, 0, "the page was brought in");

	/* The copy that may sleep brings the page in ... */
	ATF_CHECK_EQ(kcopy_op(CNT_IN, p, 64, 0, &res), 0);
	ATF_CHECK_EQ(res.co_sum, 0);
	/* ... and then there is nothing to fault for. */
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, p, 64, 0, &res), 0);

	/* From a page that is there into one that is not. */
	p[pgsz - 1] = 1;
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, p + pgsz - 1, 2, 0, &res),
	    EFAULT);
}
ATF_TC_CLEANUP(in_untouched, tc)
{
	cleanup();
}

ATF_TC_WITH_CLEANUP(out_resident);
ATF_TC_HEAD(out_resident, tc)
{
	atf_tc_set_md_var(tc, "descr", "copyout_nofault writes to memory "
	    "that is mapped for writing, also with a spin mutex held");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(out_resident, tc)
{
	struct cnt_op res;
	uint8_t *p;
	size_t i;

	setup();
	p = resident(2, 0);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT, p + 10, pgsz, 0x5a, &res), 0);
	ATF_CHECK_EQ(p[9], 0);
	for (i = 0; i < pgsz; i++)
		ATF_REQUIRE_EQ(p[10 + i], 0x5a);
	ATF_CHECK_EQ(p[10 + pgsz], 0);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT | CNT_SPIN, p, 8, 0x21, &res),
	    0);
	ATF_CHECK_EQ(p[0], 0x21);
	ATF_CHECK_EQ(p[7], 0x21);
	ATF_CHECK_EQ(p[8], 0);
}
ATF_TC_CLEANUP(out_resident, tc)
{
	cleanup();
}

ATF_TC_WITH_CLEANUP(out_fault);
ATF_TC_HEAD(out_fault, tc)
{
	atf_tc_set_md_var(tc, "descr", "copyout_nofault fails with EFAULT "
	    "where a page would have to be given, copied or made writable, "
	    "and where copyout fails too");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(out_fault, tc)
{
	struct cnt_op res;
	uint8_t *p, *q;
	int fd;

	setup();

	/* No page yet. */
	p = untouched(1);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT, p, 16, 1, &res), EFAULT);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT | CNT_SPIN, p, 16, 1, &res),
	    EFAULT);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT, p, 16, 1, &res), 0);
	ATF_CHECK_EQ(p[15], 1);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT, p, 16, 2, &res), 0);
	ATF_CHECK_EQ(p[15], 2);

	/* A page of a file mapped privately and only read so far. */
	RL(fd = open("f", O_RDWR | O_CREAT | O_TRUNC, 0600));
	RL(ftruncate(fd, (off_t)pgsz));
	q = mmap(NULL, pgsz, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
	ATF_REQUIRE(q != MAP_FAILED);
	ATF_REQUIRE_EQ(*(volatile uint8_t *)q, 0);
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, q, 16, 0, &res), 0);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT, q, 16, 3, &res), EFAULT);
	ATF_CHECK_EQ(q[0], 0);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT, q, 16, 3, &res), 0);
	ATF_CHECK_EQ(q[0], 3);

	/* Memory that may not be written. */
	p = resident(1, 4);
	RL(mprotect(p, pgsz, PROT_READ));
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT, p, 16, 5, &res), EFAULT);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT, p, 16, 5, &res), EFAULT);
	ATF_CHECK_EQ(p[0], 4);
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, p, 16, 0, &res), 0);
	ATF_CHECK_EQ(res.co_sum, 4 * 16);
}
ATF_TC_CLEANUP(out_fault, tc)
{
	cleanup();
}

ATF_TC_WITH_CLEANUP(nowhere);
ATF_TC_HEAD(nowhere, tc)
{
	atf_tc_set_md_var(tc, "descr", "Addresses with nothing behind them "
	    "and addresses of the kernel give EFAULT, as with copyin and "
	    "copyout");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(nowhere, tc)
{
	struct cnt_op res;
	uint8_t *p;
	void *k = (void *)(uintptr_t)-(intptr_t)(16 * pgsz);

	setup();
	p = resident(1, 0);
	RL(munmap(p, pgsz));
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, p, 16, 0, &res), EFAULT);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT, p, 16, 0, &res), EFAULT);
	ATF_CHECK_EQ(kcopy_op(CNT_IN, p, 16, 0, &res), EFAULT);
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT, k, 16, 0, &res), EFAULT);
	ATF_CHECK_EQ(kcopy_op(CNT_OUT_NOFAULT, k, 16, 0, &res), EFAULT);
	ATF_CHECK_EQ(kcopy_op(CNT_IN_NOFAULT | CNT_SPIN, NULL, 16, 0, &res),
	    EFAULT);
}
ATF_TC_CLEANUP(nowhere, tc)
{
	cleanup();
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, in_resident);
	ATF_TP_ADD_TC(tp, switched_in);
	ATF_TP_ADD_TC(tp, in_untouched);
	ATF_TP_ADD_TC(tp, out_resident);
	ATF_TP_ADD_TC(tp, out_fault);
	ATF_TP_ADD_TC(tp, nowhere);

	return atf_no_error();
}
