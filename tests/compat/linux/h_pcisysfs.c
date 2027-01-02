/*-
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What lspci(8) and libpciaccess read of /sys, read as a Linux program
 * reads it from a sysfs on "sys".  It holds of Linux's own as well.
 * Exits with the line of the first check that fails.
 */

#include <sys/cdefs.h>
#include <sys/null.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>
#include <compat/linux/common/linux_fcntl.h>

#define	CHECK(x)	do {						\
	if (!(x))							\
		failed(__LINE__);					\
} while (0)
#define	P(x)		((register_t)(x))

#define	DEVICES		"sys/bus/pci/devices"

static char buf[65536];
static char path[512];
static const char *current = "";

/* Says which check failed, and for which device.  */
static void __attribute__((__noreturn__))
failed(int at)
{
	char text[] = "h_pcisysfs: failed at line 00000";

	for (char *p = text + sizeof(text) - 2; at != 0; at /= 10)
		*p-- = '0' + at % 10;
	write(2, text, sizeof(text) - 1);
	write(2, " ", 1);
	write(2, current, strlen(current));
	write(2, "\n", 1);
	exit(1);
	__builtin_unreachable();
}

static char *
add(char *p, const char *s)
{

	CHECK(p + strlen(s) < path + sizeof(path));
	while (*s != '\0')
		*p++ = *s++;
	*p = '\0';
	return p;
}

/* DEVICES/<name>/<attr>, or .../<attr>/<name>/<last> */
static const char *
in(const char *name, const char *attr, const char *last)
{
	char *p;

	p = add(path, DEVICES "/");
	p = add(p, name);
	p = add(p, "/");
	p = add(p, attr);
	if (last != NULL) {
		p = add(p, "/");
		p = add(p, name);
		p = add(p, "/");
		add(p, last);
	}
	return path;
}

static int
slurp(const char *file)
{
	int fd, n, got = 0;

	CHECK((fd = open(file, LINUX_O_RDONLY)) != -1);
	while ((n = read(fd, buf + got, sizeof(buf) - 1 - got)) > 0)
		got += n;
	CHECK(n == 0);
	CHECK(close(fd) == 0);
	buf[got] = '\0';
	return got;
}

static int
digit(char c)
{

	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	return -1;
}

/* "0x" and that many digits, and a newline: the file's whole text.  */
static unsigned
number(const char *name, const char *attr, int digits)
{
	unsigned v = 0;
	int i;

	CHECK(slurp(in(name, attr, NULL)) == digits + 3);
	CHECK(buf[0] == '0' && buf[1] == 'x');
	for (i = 0; i < digits; i++) {
		CHECK(digit(buf[2 + i]) != -1);
		v = v << 4 | digit(buf[2 + i]);
	}
	CHECK(buf[2 + digits] == '\n');
	return v;
}

/* Is the line, whole, in buf?  */
static bool
line(const char *want)
{
	size_t n = strlen(want), i;
	const char *s;

	for (s = buf; *s != '\0';) {
		for (i = 0; i < n && s[i] == want[i]; i++)
			continue;
		if (i == n && s[i] == '\n')
			return true;
		while (*s != '\0' && *s++ != '\n')
			continue;
	}
	return false;
}

/* Does a line in buf start so?  */
static bool
starts(const char *want)
{
	const char *s;
	int i;

	for (s = buf; *s != '\0';) {
		for (i = 0; want[i] != '\0' && s[i] == want[i]; i++)
			continue;
		if (want[i] == '\0')
			return true;
		while (*s != '\0' && *s++ != '\n')
			continue;
	}
	return false;
}

static char *
put(char *p, const char *s)
{

	while (*s != '\0')
		*p++ = *s++;
	return p;
}

static char *
puthex(char *p, unsigned v, int digits)
{

	while (digits-- > 0)
		*p++ = "0123456789ABCDEF"[v >> (4 * digits) & 0xf];
	return p;
}

static void
resource(const char *name)
{
	const char *s;
	int lines, i, j;

	slurp(in(name, "resource", NULL));
	for (s = buf, lines = 0; *s != '\0'; lines++) {
		for (i = 0; i < 3; i++) {
			CHECK(s[0] == '0' && s[1] == 'x');
			for (j = 2; j < 18; j++)
				CHECK(digit(s[j]) != -1);
			CHECK(s[18] == (i == 2 ? '\n' : ' '));
			s += 19;
		}
	}
	/* Six BARs and the ROM; Linux lists a bridge's windows too.  */
	CHECK(lines >= 7);
}

/* The link names a directory of the name.  */
static void
leads_to(const char *link, const char *start, const char *name)
{
	int n, i, len;

	n = syscall(LINUX_SYS_readlink, P(link), P(buf), sizeof(buf) - 1);
	CHECK(n > 0);
	buf[n] = '\0';
	for (i = 0; start[i] != '\0'; i++)
		CHECK(buf[i] == start[i]);
	len = strlen(name);
	CHECK(n > len && buf[n - len - 1] == '/' &&
	    strcmp(buf + n - len, name) == 0);
}

static void
device(const char *name)
{
	unsigned vendor, product, subvendor, subproduct, revision, class;
	unsigned char config[256];
	char text[80], *p;
	int i, n, fd;

	current = name;
	CHECK(strlen(name) == 12 && name[4] == ':' && name[7] == ':' &&
	    name[10] == '.');

	vendor = number(name, "vendor", 4);
	product = number(name, "device", 4);
	subvendor = number(name, "subsystem_vendor", 4);
	subproduct = number(name, "subsystem_device", 4);
	revision = number(name, "revision", 2);
	class = number(name, "class", 6);

	/* At least the header, whoever asks.  */
	CHECK((fd = open(in(name, "config", NULL), LINUX_O_RDONLY)) != -1);
	CHECK((n = read(fd, config, sizeof(config))) >= 64);
	CHECK(close(fd) == 0);
	CHECK((unsigned)(config[0] | config[1] << 8) == vendor);
	CHECK((unsigned)(config[2] | config[3] << 8) == product);
	CHECK(config[8] == revision);
	CHECK((unsigned)(config[9] | config[10] << 8 | config[11] << 16) ==
	    class);
	if ((config[14] & 0x7f) == 0) {
		CHECK((unsigned)(config[44] | config[45] << 8) == subvendor);
		CHECK((unsigned)(config[46] | config[47] << 8) == subproduct);
	}

	p = put(text, "pci:v0000");
	p = puthex(p, vendor, 4);
	p = put(p, "d0000");
	p = puthex(p, product, 4);
	p = put(p, "sv0000");
	p = puthex(p, subvendor, 4);
	p = put(p, "sd0000");
	p = puthex(p, subproduct, 4);
	p = put(p, "bc");
	p = puthex(p, class >> 16, 2);
	p = put(p, "sc");
	p = puthex(p, class >> 8, 2);
	p = put(p, "i");
	p = puthex(p, class, 2);
	*p = '\0';
	n = slurp(in(name, "modalias", NULL));
	CHECK(n == (int)strlen(text) + 1 && line(text));

	slurp(in(name, "uevent", NULL));
	p = put(text, "PCI_SLOT_NAME=");
	p = put(p, name);
	*p = '\0';
	CHECK(line(text));
	p = put(text, "PCI_ID=");
	p = puthex(p, vendor, 4);
	p = put(p, ":");
	p = puthex(p, product, 4);
	*p = '\0';
	CHECK(line(text));

	n = slurp(in(name, "irq", NULL));
	CHECK(n >= 2 && buf[n - 1] == '\n');
	for (i = 0; i < n - 1; i++)
		CHECK(buf[i] >= '0' && buf[i] <= '9');
	CHECK(slurp(in(name, "numa_node", NULL)) >= 2);
	resource(name);

	p = add(path, DEVICES "/");
	add(p, name);
	leads_to(path, "../../../devices/pci", name);
	leads_to(in(name, "subsystem", NULL), "../../", "pci");
	current = "";
}

static void
driver(const char *name)
{
	unsigned vendor;
	int n;

	current = name;
	n = syscall(LINUX_SYS_readlink, P(in(name, "driver", NULL)), P(buf),
	    sizeof(buf) - 1);
	if (n != -1) {
		vendor = number(name, "vendor", 4);
		CHECK(slurp(in(name, "driver", "vendor")) == 7);
		CHECK((unsigned)(digit(buf[2]) << 12 | digit(buf[3]) << 8 |
		    digit(buf[4]) << 4 | digit(buf[5])) == vendor);
		/* A driver's directory leads back to its devices.  */
		slurp(in(name, "uevent", NULL));
		CHECK(starts("DRIVER="));
	}
	current = "";
}

static char names[4096][13];

void
_start(void)
{
	static char dents[4096];
	int fd, n, off, count = 0, i;

	CHECK((fd = open(DEVICES, LINUX_O_RDONLY)) != -1);
	while ((n = syscall(LINUX_SYS_getdents64, fd, P(dents),
	    sizeof(dents))) > 0) {
		for (off = 0; off < n;) {
			/* ino 8, off 8, reclen 2, type 1, name */
			const unsigned char *d = (unsigned char *)dents + off;
			const char *name = (const char *)d + 19;

			off += d[16] | d[17] << 8;
			if (name[0] == '.')
				continue;
			CHECK(count < 4096 && strlen(name) == 12);
			for (i = 0; i < 13; i++)
				names[count][i] = name[i];
			count++;
		}
	}
	CHECK(n == 0 && count > 0);
	CHECK(close(fd) == 0);

	for (i = 0; i < count; i++) {
		device(names[i]);
		driver(names[i]);
	}
	exit(0);
}
