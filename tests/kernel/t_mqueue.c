/*	$NetBSD: t_mqueue.c,v 1.7 2026/02/15 13:13:36 christos Exp $ */

/*
 * Test for POSIX message queue priority handling.
 *
 * This file is in the Public Domain.
 */

#include <sys/stat.h>
#include <sys/sysctl.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define	MQ_PRIO_BASE	24

static void
send_msgs(mqd_t mqfd)
{
	char msg[2];

	msg[1] = '\0';

	msg[0] = 'a';
	ATF_REQUIRE_MSG(mq_send(mqfd, msg, sizeof(msg), MQ_PRIO_BASE) != -1,
	    "mq_send 1 failed: %d", errno);

	msg[0] = 'b';
	ATF_REQUIRE_MSG(mq_send(mqfd, msg, sizeof(msg), MQ_PRIO_BASE + 1) != -1,
	    "mq_send 2 failed: %d", errno);

	msg[0] = 'c';
	ATF_REQUIRE_MSG(mq_send(mqfd, msg, sizeof(msg), MQ_PRIO_BASE) != -1,
	    "mq_send 3 failed: %d", errno);

	msg[0] = 'd';
	ATF_REQUIRE_MSG(mq_send(mqfd, msg, sizeof(msg), MQ_PRIO_BASE - 1) != -1,
	    "mq_send 4 failed: %d", errno);

	msg[0] = 'e';
	ATF_REQUIRE_MSG(mq_send(mqfd, msg, sizeof(msg), 0) != -1,
	    "mq_send 5 failed: %d", errno);

	msg[0] = 'f';
	ATF_REQUIRE_MSG(mq_send(mqfd, msg, sizeof(msg), MQ_PRIO_BASE + 1) != -1,
	    "mq_send 6 failed: %d", errno);
}

static void
receive_msgs(mqd_t mqfd)
{
	struct mq_attr mqa;
	char *m;
	unsigned p;
	int len;

	ATF_REQUIRE_MSG(mq_getattr(mqfd, &mqa) != -1, "mq_getattr failed %d",
	    errno);

	len = mqa.mq_msgsize;
	m = calloc(1, len);
	ATF_REQUIRE_MSG(m != NULL, "calloc failed");

	ATF_REQUIRE_MSG(mq_receive(mqfd, m, len, &p) != -1,
	    "mq_receive 1 failed: %d", errno);
	ATF_REQUIRE_MSG(p == (MQ_PRIO_BASE + 1) && m[0] == 'b',
	    "mq_receive 1 prio/data mismatch");

	ATF_REQUIRE_MSG(mq_receive(mqfd, m, len, &p) != -1,
	    "mq_receive 2 failed: %d", errno);
	ATF_REQUIRE_MSG(p == (MQ_PRIO_BASE + 1) && m[0] == 'f',
	    "mq_receive 2 prio/data mismatch");

	ATF_REQUIRE_MSG(mq_receive(mqfd, m, len, &p) != -1,
	    "mq_receive 3 failed: %d", errno);
	ATF_REQUIRE_MSG(p == MQ_PRIO_BASE && m[0] == 'a',
	    "mq_receive 3 prio/data mismatch");

	ATF_REQUIRE_MSG(mq_receive(mqfd, m, len, &p) != -1,
	    "mq_receive 4 failed: %d", errno);
	ATF_REQUIRE_MSG(p == MQ_PRIO_BASE && m[0] == 'c',
	    "mq_receive 4 prio/data mismatch");

	ATF_REQUIRE_MSG(mq_receive(mqfd, m, len, &p) != -1,
	    "mq_receive 5 failed: %d", errno);
	ATF_REQUIRE_MSG(p == (MQ_PRIO_BASE - 1) && m[0] == 'd',
	    "mq_receive 5 prio/data mismatch");

	ATF_REQUIRE_MSG(mq_receive(mqfd, m, len, &p) != -1,
	    "mq_receive 6 failed: %d", errno);
	ATF_REQUIRE_MSG(p == 0 && m[0] == 'e',
	    "mq_receive 6 prio/data mismatch");
}

ATF_TC(mqueue);
ATF_TC_HEAD(mqueue, tc)
{

	atf_tc_set_md_var(tc, "timeout", "60");
	atf_tc_set_md_var(tc, "descr", "Checks mqueue send/receive");
}

ATF_TC_BODY(mqueue, tc)
{
	int status;
	char mq_name[64];

	snprintf(mq_name, sizeof(mq_name), "/t_mqueue.%d", getpid());

	mqd_t mqfd;

	mqfd = mq_open(mq_name, O_RDWR | O_CREAT,
	    S_IRUSR | S_IRWXG | S_IROTH, NULL);
	ATF_REQUIRE_MSG(mqfd != (mqd_t)-1, "mq_open(%s, ...) failed: %d", mq_name, errno);

	send_msgs(mqfd);
	receive_msgs(mqfd);

	status = mq_close(mqfd);
	ATF_REQUIRE_MSG(status == 0, "mq_close failed: %d", errno);
}

ATF_TC(mqueue_accmode);
ATF_TC_HEAD(mqueue_accmode, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that mq_open takes only O_RDONLY, O_WRONLY and O_RDWR");
}

ATF_TC_BODY(mqueue_accmode, tc)
{
	static const int bad[] = {
		O_EXEC, O_SEARCH, O_WRONLY | O_EXEC, O_RDWR | O_SEARCH,
		O_ACCMODE,
	};
	char mq_name[64];
	mqd_t mqfd;
	size_t i;

	snprintf(mq_name, sizeof(mq_name), "/t_mqueue_acc.%d", getpid());
	for (i = 0; i < __arraycount(bad); i++) {
		errno = 0;
		mqfd = mq_open(mq_name, bad[i] | O_CREAT, 0600, NULL);
		ATF_CHECK_MSG(mqfd == (mqd_t)-1 && errno == EINVAL,
		    "oflag %#x: %s", bad[i],
		    mqfd == (mqd_t)-1 ? strerror(errno) : "opened");
		if (mqfd != (mqd_t)-1) {
			mq_close(mqfd);
			mq_unlink(mq_name);
		}
	}
	mqfd = mq_open(mq_name, O_WRONLY | O_CREAT, 0600, NULL);
	ATF_REQUIRE_MSG(mqfd != (mqd_t)-1, "mq_open O_WRONLY: %s",
	    strerror(errno));
	ATF_CHECK_EQ(mq_close(mqfd), 0);
	ATF_CHECK_EQ(mq_unlink(mq_name), 0);
}

/*
 * POSIX mq_send() limits only the upper end: "[EMSGSIZE] The specified
 * message length, msg_len, exceeds the message size attribute of the
 * message queue."  An empty message is a message, and a queue whose
 * attribute is the largest mq_open() allows takes messages that long.
 */
ATF_TC(mqueue_lengths);
ATF_TC_HEAD(mqueue_lengths, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "mq_send takes empty and largest-size messages");
}

ATF_TC_BODY(mqueue_lengths, tc)
{
	struct mq_attr attr;
	char mq_name[64], *buf;
	size_t len;
	ssize_t n;
	mqd_t mqfd;
	int max;

	len = sizeof(max);
	ATF_REQUIRE(sysctlbyname("kern.mqueue.mq_max_msgsize", &max, &len,
	    NULL, 0) == 0);
	ATF_REQUIRE((buf = calloc(1, (size_t)max)) != NULL);

	snprintf(mq_name, sizeof(mq_name), "/t_mqueue_len.%d", getpid());
	memset(&attr, 0, sizeof(attr));
	attr.mq_maxmsg = 2;
	attr.mq_msgsize = max;
	/* Non-blocking: a refused send must not leave a receive waiting. */
	mqfd = mq_open(mq_name, O_RDWR | O_CREAT | O_NONBLOCK, 0600, &attr);
	ATF_REQUIRE_MSG(mqfd != (mqd_t)-1, "mq_open: %s", strerror(errno));
	ATF_CHECK_EQ(mq_unlink(mq_name), 0);

	ATF_CHECK_MSG(mq_send(mqfd, buf, 0, 1) == 0,
	    "empty message: %s", strerror(errno));
	ATF_CHECK_MSG(mq_send(mqfd, buf, (size_t)max, 0) == 0,
	    "message of mq_msgsize (%d): %s", max, strerror(errno));
	n = mq_receive(mqfd, buf, (size_t)max, NULL);
	ATF_CHECK_EQ_MSG(n, 0, "first receive: %zd", n);
	n = mq_receive(mqfd, buf, (size_t)max, NULL);
	ATF_CHECK_EQ_MSG(n, (ssize_t)max, "second receive: %zd", n);

	errno = 0;
	ATF_CHECK(mq_send(mqfd, buf, (size_t)max + 1, 0) == -1 &&
	    errno == EMSGSIZE);
	ATF_CHECK_EQ(mq_close(mqfd), 0);
	free(buf);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, mqueue); 
	ATF_TP_ADD_TC(tp, mqueue_accmode);
	ATF_TP_ADD_TC(tp, mqueue_lengths);

	return atf_no_error();
}
