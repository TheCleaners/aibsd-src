/*	$NetBSD: init_bcm43xx.c,v 1.6 2023/02/07 20:45:44 mlelstv Exp $	*/

/*-
 * Copyright (c) 2017 Nathanial Sloss <nathanialsloss@yahoo.com.au>
 * All rights reserved.
 *
 * Copyright (c) 2008 Iain Hibbert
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * init information in this file gleaned from hciattach(8)
 * command from BlueZ for Linux - see http://www.bluez.org/
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD: init_bcm43xx.c,v 1.6 2023/02/07 20:45:44 mlelstv Exp $");

#include <sys/param.h>
#include <sys/sysctl.h>

#include <bluetooth.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "btattach.h"
#include "firmload.h"

#define HCI_CMD_BCM43XX_SET_UART_BAUD_RATE	\
	HCI_OPCODE(HCI_OGF_VENDOR, 0x018)

#define HCI_CMD_BCM43XX_SET_BDADDR		\
	HCI_OPCODE(HCI_OGF_VENDOR, 0x006)

#define HCI_CMD_BCM43XX_SET_CLOCK		\
	HCI_OPCODE(HCI_OGF_VENDOR, 0x045)

#define HCI_CMD_43XXFWDN 			\
	HCI_OPCODE(HCI_OGF_VENDOR, 0x02e)

#define HCI_CMD_GET_LOCAL_NAME			0x0c14

#define BCM43XX_CLK_48	1
#define BCM43XX_CLK_24	2

static int bcm43xx_cmd(int, uint16_t, const void *, size_t, void *, size_t *,
    int);
static int bcm43xx_set_speed(int, unsigned int);
static int bcm43xx_host_speed(int, unsigned int);
static int bcm43xx_find_speed(int, unsigned int, unsigned int);

static int
bcm43xx_get_local_name(int fd, char *name, size_t namelen)
{
	char buf[HCI_UNIT_NAME_SIZE + 1];
	size_t len = HCI_UNIT_NAME_SIZE;

	/* A controller waiting for its firmware may not answer at all. */
	if (bcm43xx_cmd(fd, HCI_CMD_GET_LOCAL_NAME, NULL, 0, buf, &len,
	    2000) != 0)
		return EIO;
	buf[len] = '\0';
	strlcpy(name, buf, namelen);
	return name[0] != '\0' ? 0 : EIO;
}

void
init_bcm43xx(int fd, unsigned int speed)
{
	struct termios tio;
	unsigned int init_speed;
	uint8_t fw_buf[1024];
	bool fast;
	int fwfd, fw_len;
	uint16_t fw_cmd;
	char local_name[256], model[128];
	char fw[sizeof(local_name) + sizeof(model) + 8];
	char suffix[sizeof(model) + 8];
	size_t len;
	int n;

	memset(local_name, 0, sizeof(local_name));

	if ((n = bcm43xx_cmd(fd, HCI_CMD_RESET, NULL, 0, NULL, NULL,
	    1000)) < 0) {
		fprintf(stderr, "No answer to reset\n");
		return;
	}
	if (n > 0)
		warnx("Reset refused, status %#x", n);

	/*
	 * The firmware is <name>.<hw.model>.hcd or <name>.hcd, as in
	 * Raspberry Pi's bluez-firmware, where boards with either of two
	 * chips have a file per chip.  A controller powered up in autobaud
	 * mode answers nothing but reset and the download commands until
	 * its firmware is loaded: then the name comes from -n, or the board
	 * has a single file.
	 */
	len = sizeof(model);
	if (sysctlbyname("hw.model", model, &len, NULL, 0) == -1)
		model[0] = '\0';

	if (bcm43xx_get_local_name(fd, local_name, sizeof(local_name)) == 0 ||
	    (opt_name != NULL &&
	    strlcpy(local_name, opt_name, sizeof(local_name)) > 0)) {
		fwfd = -1;
		if (model[0] != '\0') {
			snprintf(fw, sizeof(fw), "%s.%s.hcd", local_name, model);
			fwfd = firmware_open("bcm43xx", fw);
		}
		if (fwfd < 0) {
			snprintf(fw, sizeof(fw), "%s.hcd", local_name);
			fwfd = firmware_open("bcm43xx", fw);
		}
	} else if (model[0] != '\0') {
		snprintf(suffix, sizeof(suffix), ".%s.hcd", model);
		n = firmware_find("bcm43xx", suffix, fw, sizeof(fw));
		if (n != 1) {
			fprintf(stderr, n > 1 ?
			    "Board %s has firmware for more than one"
			    " controller, use -n\n" :
			    "No local name and no firmware for board %s,"
			    " use -n\n",
			    model);
			return;
		}
		fwfd = firmware_open("bcm43xx", fw);
	} else {
		fprintf(stderr, "Couldn't read local name\n");
		return;
	}
	if (fwfd < 0) {
		fprintf(stderr, "Unable to open firmware bcm43xx/%s: %s\n",
		    fw, strerror(errno));
		return;
	}

	/*
	 * Download at the operating speed when the controller takes it.
	 * Launching the patch restarts the controller at its initial
	 * speed, so the host goes back to that before the reset.
	 */
	if (tcgetattr(fd, &tio) == -1) {
		warn("tcgetattr");
		close(fwfd);
		return;
	}
	init_speed = cfgetospeed(&tio);
	fast = false;
	if (speed != init_speed) {
		if (bcm43xx_set_speed(fd, speed) == 0 &&
		    bcm43xx_host_speed(fd, speed) == 0)
			fast = true;
		else if ((n = bcm43xx_find_speed(fd, init_speed, speed)) < 0)
			errx(EXIT_FAILURE, "Controller lost changing speed");
		else
			fast = n == 1;
	}

	if (bcm43xx_cmd(fd, HCI_CMD_43XXFWDN, NULL, 0, NULL, NULL, 1000) != 0) {
		fprintf(stderr, "No answer to firmware download\n");
		close(fwfd);
		return;
	}
	usleep(50000);		/* the minidriver starts */

	while (read(fwfd, &fw_buf[1], 3) == 3) {
		fw_buf[0] = HCI_CMD_PKT;
		fw_len = fw_buf[3];
		if (read(fwfd, &fw_buf[4], fw_len) != fw_len)
			break;
		fw_cmd = fw_buf[2] << 8 | fw_buf[1];
		if (bcm43xx_cmd(fd, fw_cmd, &fw_buf[4], fw_len, NULL, NULL,
		    1000) != 0) {
			fprintf(stderr, "No answer to firmware command %#x\n",
			    fw_cmd);
			close(fwfd);
			return;
		}
	}
	close(fwfd);
	usleep(250000);		/* the patched firmware starts */

	if (fast && bcm43xx_host_speed(fd, init_speed) != 0)
		err(EXIT_FAILURE, "tcsetattr");
	/* Refused is still alive; only silence means it is lost. */
	if ((n = bcm43xx_cmd(fd, HCI_CMD_RESET, NULL, 0, NULL, NULL,
	    1000)) < 0)
		errx(EXIT_FAILURE, "No answer to reset after firmware");
	if (n > 0)
		warnx("Reset after firmware refused, status %#x", n);

	/* The caller sets the host to speed next. */
	if (speed != init_speed && bcm43xx_set_speed(fd, speed) != 0)
		errx(EXIT_FAILURE, "Controller refused speed %u", speed);
}

/*
 * Read one byte by the deadline end.
 */
static int
bcm43xx_getc(int fd, const struct timespec *end)
{
	struct pollfd pfd = { .fd = fd, .events = POLLIN };
	struct timespec now;
	uint8_t c;
	long left;

	clock_gettime(CLOCK_MONOTONIC, &now);
	left = (end->tv_sec - now.tv_sec) * 1000 +
	    (end->tv_nsec - now.tv_nsec) / 1000000L;
	if (left <= 0 || poll(&pfd, 1, (int)left) != 1 || read(fd, &c, 1) != 1)
		return -1;
	return c;
}

/*
 * Send a command and wait up to ms milliseconds for its Command Complete
 * event.  Other packets and noise are skipped: the line may carry
 * garbage around speed changes.  The return parameters after the status
 * go to rp, up to *rlen bytes, and *rlen becomes their length.  Returns
 * the command's status, 0 for success, or -1 when no answer came.
 */
static int
bcm43xx_cmd(int fd, uint16_t opcode, const void *param, size_t plen,
    void *rp, size_t *rlen, int ms)
{
	struct timespec end;
	uint8_t ev[255];
	int c, code, len, i;

	if (uart_send_cmd(fd, opcode, __UNCONST(param), plen) != 0)
		return -1;
	clock_gettime(CLOCK_MONOTONIC, &end);
	end.tv_sec += ms / 1000;
	end.tv_nsec += (ms % 1000) * 1000000L;
	if (end.tv_nsec >= 1000000000L) {
		end.tv_sec++;
		end.tv_nsec -= 1000000000L;
	}
	for (;;) {
		do {
			if ((c = bcm43xx_getc(fd, &end)) < 0)
				return -1;
		} while (c != HCI_EVENT_PKT);
		if ((code = bcm43xx_getc(fd, &end)) < 0 ||
		    (len = bcm43xx_getc(fd, &end)) < 0)
			return -1;
		for (i = 0; i < len; i++) {
			if ((c = bcm43xx_getc(fd, &end)) < 0)
				return -1;
			ev[i] = c;
		}
		if (opt_debug) {
			printf(">> 04 %02x %02x", code, len);
			for (i = 0; i < len; i++)
				printf(" %02x", ev[i]);
			printf("\n");
		}
		/* Complete: packets, opcode (2), status, parameters.  */
		if (code != HCI_EVENT_COMMAND_COMPL || len < 4 ||
		    (ev[1] | ev[2] << 8) != opcode)
			continue;
		if (rp != NULL && rlen != NULL) {
			*rlen = MIN(*rlen, (size_t)(len - 4));
			memcpy(rp, &ev[4], *rlen);
		}
		return ev[3];
	}
}

/*
 * After a failed speed change, find the speed the controller answers
 * at: 0 for init, 1 for speed, -1 for neither.
 */
static int
bcm43xx_find_speed(int fd, unsigned int init, unsigned int speed)
{
	const unsigned int s[2] = { init, speed };
	int i;

	for (i = 0; i < 2; i++) {
		if (bcm43xx_host_speed(fd, s[i]) == 0 &&
		    bcm43xx_cmd(fd, HCI_CMD_RESET, NULL, 0, NULL, NULL,
		    500) == 0)
			return i;
	}
	return -1;
}

/*
 * Set the controller's UART to speed.  It answers at the old speed and
 * then switches.
 */
static int
bcm43xx_set_speed(int fd, unsigned int speed)
{
	uint8_t rate[6], clock = BCM43XX_CLK_48;

	/*
	 * Speeds above 3 Mbaud need the 48 MHz UART clock.  Below, the
	 * default 24 MHz one serves, and some controllers refuse the
	 * clock command.
	 */
	if (speed > 3000000 &&
	    bcm43xx_cmd(fd, HCI_CMD_BCM43XX_SET_CLOCK, &clock, sizeof(clock),
	    NULL, NULL, 1000) != 0)
		return -1;

	memset(rate, 0, sizeof(rate));
	rate[2] = speed;
	rate[3] = speed >> 8;
	rate[4] = speed >> 16;
	rate[5] = speed >> 24;
	return bcm43xx_cmd(fd, HCI_CMD_BCM43XX_SET_UART_BAUD_RATE, rate,
	    sizeof(rate), NULL, NULL, 1000);
}

static int
bcm43xx_host_speed(int fd, unsigned int speed)
{
	struct termios tio;

	if (tcgetattr(fd, &tio) == -1 || cfsetspeed(&tio, speed) == -1 ||
	    tcsetattr(fd, TCSADRAIN, &tio) == -1)
		return -1;
	(void)tcflush(fd, TCIFLUSH);	/* bytes from the old speed */
	return 0;
}
