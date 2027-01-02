/*	$NetBSD$	*/

/*
 * Copyright (c) 2027 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What sysfs shows of PCI (sys/dev/pci/pci_sysfs.c), held against the
 * configuration space and the drivers as /dev/pci* and drvctl(4) have
 * them.  These run on the machine as it is, need root and a PCI bus,
 * and mount a sysfs of their own.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/drvctlio.h>
#include <sys/endian.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <dev/pci/pcidevs.h>
#include <dev/pci/pciio.h>
#include <dev/pci/pcireg.h>

#include <atf-c.h>
#include <ctype.h>
#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define	SYS	"sys"
#define	DEVICES	SYS "/bus/pci/devices"

#define	MAXFUNCS	1024
#define	MAXPCIS		256

struct bus {
	int		fd;		/* /dev/pciN */
	int		unit;
	unsigned	domain, bus, maxdevs;
};

struct func {
	const struct bus *bus;
	unsigned	dev, func;
	uint32_t	id, class, bhlc;
	char		name[32];
};

static struct bus buses[MAXPCIS];
static unsigned nbuses;
static struct func funcs[MAXFUNCS];
static unsigned nfuncs;

/*
 * The configuration space and the drivers
 */

static uint32_t
cfg_at(const struct bus *b, unsigned dev, unsigned func, unsigned reg)
{
	struct pciio_bdf_cfgreg r = {
		.bus = b->bus,
		.device = dev,
		.function = func,
		.cfgreg = { .reg = reg },
	};

	ATF_REQUIRE_EQ_MSG(ioctl(b->fd, PCI_IOC_BDF_CFGREAD, &r), 0,
	    "PCI_IOC_BDF_CFGREAD %#x: %s", reg, strerror(errno));
	return r.cfgreg.val;
}

static uint32_t
cfg(const struct func *f, unsigned reg)
{

	return cfg_at(f->bus, f->dev, f->func, reg);
}

static bool
valid_id(uint32_t id)
{

	return PCI_VENDOR(id) != PCI_VENDOR_INVALID && PCI_VENDOR(id) != 0;
}

static unsigned
hdrtype(const struct func *f)
{

	return PCI_HDRTYPE_TYPE(f->bhlc);
}

static unsigned
findcap(const struct func *f, unsigned cap)
{
	unsigned off, n;
	uint32_t v;

	if ((cfg(f, PCI_COMMAND_STATUS_REG) &
	    PCI_STATUS_CAPLIST_SUPPORT) == 0)
		return 0;
	off = cfg(f, hdrtype(f) == PCI_HDRTYPE_PCB ?
	    PCI_CARDBUS_CAPLISTPTR_REG : PCI_CAPLISTPTR_REG) & 0xfc;
	for (n = 0; off >= 0x40 && n < 48; n++) {
		v = cfg(f, off);
		if (PCI_CAPLIST_CAP(v) == cap)
			return off;
		off = PCI_CAPLIST_NEXT(v) & 0xfc;
	}
	return 0;
}

static uint32_t
subsystem(const struct func *f)
{
	unsigned off;

	switch (hdrtype(f)) {
	case PCI_HDRTYPE_DEVICE:
		return cfg(f, PCI_SUBSYS_ID_REG);
	case PCI_HDRTYPE_PCB:
		return cfg(f, 0x40);
	default:
		off = findcap(f, PCI_CAP_SUBVENDOR);
		return off != 0 ? cfg(f, off + 4) : 0;
	}
}

/* The device NetBSD has at the function, or "".  */
static void
driver_of(const struct func *f, char *name, size_t size)
{
	struct pciio_drvname dn = { .device = f->dev, .function = f->func };

	name[0] = '\0';
	if (ioctl(f->bus->fd, PCI_IOC_DRVNAME, &dn) == -1) {
		ATF_REQUIRE_EQ_MSG(errno, ENXIO, "PCI_IOC_DRVNAME: %s",
		    strerror(errno));
		return;
	}
	strlcpy(name, dn.name, size);
}

/* Is the device of that driver: its name and a unit number?  */
static bool
is_unit_of(const char *device, const char *driver)
{
	size_t n = strlen(driver);

	if (n == 0)
		return device[0] == '\0';
	if (strncmp(device, driver, n) != 0 || device[n] == '\0')
		return false;
	for (device += n; *device != '\0'; device++) {
		if (!isdigit((unsigned char)*device))
			return false;
	}
	return true;
}

static void
setup(void)
{
	struct pciio_businfo info;
	struct bus *b;
	struct func *f;
	char path[32];
	unsigned unit, dev, func, nf, domain;
	uint32_t id, bhlc;
	int fd;

	for (unit = 0; unit < MAXPCIS; unit++) {
		snprintf(path, sizeof(path), "/dev/pci%u", unit);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) == -1)
			continue;
		if (ioctl(fd, PCI_IOC_BUSINFO, &info) == -1) {
			close(fd);
			continue;
		}
		if (ioctl(fd, PCI_IOC_SEGMENT, &domain) == -1)
			domain = 0;
		b = &buses[nbuses++];
		b->fd = fd;
		b->unit = unit;
		b->domain = domain;
		b->bus = info.busno;
		b->maxdevs = info.maxdevs;

		for (dev = 0; dev < b->maxdevs; dev++) {
			if (!valid_id(cfg_at(b, dev, 0, PCI_ID_REG)))
				continue;
			bhlc = cfg_at(b, dev, 0, PCI_BHLC_REG);
			nf = PCI_HDRTYPE_MULTIFN(bhlc) ? 8 : 1;
			for (func = 0; func < nf; func++) {
				id = cfg_at(b, dev, func, PCI_ID_REG);
				if (!valid_id(id))
					continue;
				ATF_REQUIRE(nfuncs < MAXFUNCS);
				f = &funcs[nfuncs++];
				f->bus = b;
				f->dev = dev;
				f->func = func;
				f->id = id;
				f->class = cfg_at(b, dev, func,
				    PCI_CLASS_REG);
				f->bhlc = cfg_at(b, dev, func, PCI_BHLC_REG);
				snprintf(f->name, sizeof(f->name),
				    "%04x:%02x:%02x.%u", b->domain, b->bus,
				    dev, func);
			}
		}
	}
	if (nfuncs == 0)
		atf_tc_skip("no PCI functions");
}

static void
mount_sys(void)
{

	ATF_REQUIRE_MSG(mkdir(SYS, 0755) == 0 || errno == EEXIST,
	    "mkdir: %s", strerror(errno));
	ATF_REQUIRE_MSG(mount(MOUNT_SYSFS, SYS, MNT_RDONLY, NULL, 0) == 0,
	    "mount sysfs: %s", strerror(errno));
}

static void
unmount_sys(void)
{

	(void)unmount(SYS, MNT_FORCE);
}

/*
 * Files
 */

static void
path_of(const struct func *f, const char *attr, char *path, size_t size)
{

	snprintf(path, size, DEVICES "/%s/%s", f->name, attr);
}

/* The bytes of the file; -1 and errno if it cannot be read.  */
static ssize_t
slurp(const char *path, void *buf, size_t size)
{
	ssize_t n, got = 0;
	int fd, error;

	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) == -1)
		return -1;
	while ((size_t)got < size &&
	    (n = read(fd, (char *)buf + got, size - got)) != 0) {
		if (n == -1) {
			error = errno;
			close(fd);
			errno = error;
			return -1;
		}
		got += n;
	}
	close(fd);
	return got;
}

static const char *
text(const struct func *f, const char *attr)
{
	static char buf[8192];
	char path[PATH_MAX];
	ssize_t n;

	path_of(f, attr, path, sizeof(path));
	n = slurp(path, buf, sizeof(buf) - 1);
	ATF_REQUIRE_MSG(n != -1, "%s: %s", path, strerror(errno));
	buf[n] = '\0';
	return buf;
}

static void __printflike(3, 4)
expect(const struct func *f, const char *attr, const char *fmt, ...)
{
	char want[256];
	const char *got;
	va_list va;

	va_start(va, fmt);
	vsnprintf(want, sizeof(want), fmt, va);
	va_end(va);
	got = text(f, attr);
	ATF_CHECK_MSG(strcmp(got, want) == 0, "%s/%s is \"%s\", not \"%s\"",
	    f->name, attr, got, want);
}

/* irq is the interrupt line register's, if there is a pin.  */
static void
check_irq(const struct func *f)
{
	const uint32_t intr = cfg(f, PCI_INTERRUPT_REG);

	expect(f, "irq", "%u\n", PCI_INTERRUPT_PIN(intr) != 0 ?
	    (unsigned)PCI_INTERRUPT_LINE(intr) : 0);
}

static bool
has(const struct func *f, const char *attr)
{
	char path[PATH_MAX];
	struct stat st;

	path_of(f, attr, path, sizeof(path));
	if (lstat(path, &st) == 0)
		return true;
	ATF_REQUIRE_MSG(errno == ENOENT, "%s: %s", path, strerror(errno));
	return false;
}

/* The last part of where the link leads, or "" if there is none.  */
static void
link_name(const char *path, char *name, size_t size)
{
	char target[PATH_MAX];
	const char *p;
	ssize_t n;

	name[0] = '\0';
	n = readlink(path, target, sizeof(target) - 1);
	if (n == -1) {
		ATF_REQUIRE_MSG(errno == ENOENT, "%s: %s", path,
		    strerror(errno));
		return;
	}
	target[n] = '\0';
	p = strrchr(target, '/');
	strlcpy(name, p != NULL ? p + 1 : target, size);
}

static bool
same_file(const char *a, const char *b)
{
	struct stat sa, sb;

	return stat(a, &sa) == 0 && stat(b, &sb) == 0 &&
	    sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}

static const struct func *
func_named(const char *name)
{
	unsigned i;

	for (i = 0; i < nfuncs; i++) {
		if (strcmp(funcs[i].name, name) == 0)
			return &funcs[i];
	}
	return NULL;
}

/* A display driver from Linux has put its card below the function.  */
static bool
has_drm(const struct func *f)
{

	return has(f, "drm");
}

/*
 * Every function is there, with what it says it is
 */

ATF_TC_WITH_CLEANUP(devices);
ATF_TC_HEAD(devices, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "every PCI function is in sysfs, with its identity");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(devices, tc)
{
	const struct func *f, *g;
	const struct bus *b;
	struct dirent *de;
	struct stat st;
	char want[64], path[PATH_MAX];
	const char *got;
	unsigned i, j, domain, busno, dev, func, n, nvga, nboot;
	uint32_t subid;
	long ncpu;
	DIR *dir;

	setup();
	mount_sys();
	ncpu = sysconf(_SC_NPROCESSORS_CONF);

	nvga = nboot = 0;
	for (i = 0; i < nfuncs; i++) {
		f = &funcs[i];
		subid = subsystem(f);
		expect(f, "vendor", "0x%04x\n", PCI_VENDOR(f->id));
		expect(f, "device", "0x%04x\n", PCI_PRODUCT(f->id));
		expect(f, "subsystem_vendor", "0x%04x\n",
		    (unsigned)PCI_SUBSYS_VENDOR(subid));
		expect(f, "subsystem_device", "0x%04x\n",
		    (unsigned)PCI_SUBSYS_ID(subid));
		expect(f, "revision", "0x%02x\n", PCI_REVISION(f->class));
		expect(f, "class", "0x%06x\n", f->class >> 8);
		check_irq(f);
		expect(f, "numa_node", "-1\n");
		if (ncpu == 1)
			expect(f, "local_cpulist", "0\n");
		else
			expect(f, "local_cpulist", "0-%ld\n", ncpu - 1);
		ATF_CHECK(strlen(text(f, "local_cpus")) > 1);
		got = text(f, "enable");
		ATF_CHECK_MSG(strcmp(got, "0\n") == 0 ||
		    strcmp(got, "1\n") == 0, "%s/enable is \"%s\"", f->name,
		    got);
		got = text(f, "power_state");
		ATF_CHECK_MSG(strncmp(got, "D", 1) == 0, "%s/power_state is "
		    "\"%s\"", f->name, got);
		expect(f, "modalias",
		    "pci:v%08Xd%08Xsv%08Xsd%08Xbc%02Xsc%02Xi%02X\n",
		    PCI_VENDOR(f->id), PCI_PRODUCT(f->id),
		    (unsigned)PCI_SUBSYS_VENDOR(subid), (unsigned)PCI_SUBSYS_ID(subid),
		    PCI_CLASS(f->class), PCI_SUBCLASS(f->class),
		    PCI_INTERFACE(f->class));

		got = text(f, "uevent");
		snprintf(want, sizeof(want), "PCI_SLOT_NAME=%s\n", f->name);
		ATF_CHECK_MSG(strstr(got, want) != NULL, "%s: uevent:\n%s",
		    f->name, got);
		snprintf(want, sizeof(want), "PCI_ID=%04X:%04X\n",
		    PCI_VENDOR(f->id), PCI_PRODUCT(f->id));
		ATF_CHECK(strstr(got, want) != NULL);
		snprintf(want, sizeof(want), "PCI_CLASS=%04X\n",
		    f->class >> 8);
		ATF_CHECK(strstr(got, want) != NULL);
		snprintf(want, sizeof(want), "PCI_SUBSYS_ID=%04X:%04X\n",
		    (unsigned)PCI_SUBSYS_VENDOR(subid), (unsigned)PCI_SUBSYS_ID(subid));
		ATF_CHECK(strstr(got, want) != NULL);
		ATF_CHECK(strstr(got, "MODALIAS=pci:v") != NULL);

		ATF_CHECK_EQ(has(f, "boot_vga"), (f->class >> 16) == 0x0300);
		if (has(f, "boot_vga")) {
			nvga++;
			got = text(f, "boot_vga");
			if (strcmp(got, "1\n") == 0)
				nboot++;
			else
				ATF_CHECK_STREQ(got, "0\n");
		}
		ATF_CHECK_EQ(has(f, "current_link_speed"),
		    findcap(f, PCI_CAP_PCIEXPRESS) != 0);
		ATF_CHECK_EQ(has(f, "max_link_width"),
		    findcap(f, PCI_CAP_PCIEXPRESS) != 0);
		ATF_CHECK(has(f, "subsystem"));
		path_of(f, "subsystem", path, sizeof(path));
		ATF_CHECK_MSG(same_file(path, SYS "/bus/pci"), "%s", path);
	}
	if (nvga != 0)
		ATF_CHECK_EQ_MSG(nboot, 1, "%u boot displays", nboot);

	/* And nothing that is not there.  */
	ATF_REQUIRE((dir = opendir(DEVICES)) != NULL);
	n = 0;
	while ((de = readdir(dir)) != NULL) {
		if (de->d_name[0] == '.')
			continue;
		n++;
		ATF_REQUIRE_MSG(sscanf(de->d_name, "%x:%x:%x.%u", &domain,
		    &busno, &dev, &func) == 4, "%s", de->d_name);
		for (j = 0, b = NULL; j < nbuses; j++) {
			if (buses[j].bus == busno && buses[j].domain == domain)
				b = &buses[j];
		}
		ATF_REQUIRE_MSG(b != NULL, "%s: no such bus", de->d_name);
		ATF_CHECK_MSG(valid_id(cfg_at(b, dev, func, PCI_ID_REG)),
		    "%s: no such function", de->d_name);
	}
	closedir(dir);
	ATF_CHECK_MSG(n >= nfuncs, "%u devices, %u functions", n, nfuncs);
	for (i = 0; i < nfuncs; i++) {
		g = &funcs[i];
		snprintf(path, sizeof(path), DEVICES "/%s/vendor", g->name);
		ATF_CHECK_MSG(stat(path, &st) == 0, "%s is not there", path);
	}
}
ATF_TC_CLEANUP(devices, tc)
{

	unmount_sys();
}

/*
 * The configuration space
 */

static size_t
config_size(const struct func *f)
{
	struct stat st;
	char path[PATH_MAX];

	path_of(f, "config", path, sizeof(path));
	ATF_REQUIRE_MSG(stat(path, &st) == 0, "%s: %s", path,
	    strerror(errno));
	return st.st_size;
}

static void
check_config(const struct func *f)
{
	static uint8_t buf[PCI_EXTCONF_SIZE + 16];
	char path[PATH_MAX];
	size_t size, off;
	uint32_t v, w;
	uint16_t h;
	ssize_t n;
	int fd;

	size = config_size(f);
	ATF_REQUIRE_MSG(size == 256 || size == 4096, "%s: %zu bytes",
	    f->name, size);
	if (findcap(f, PCI_CAP_PCIEXPRESS) != 0 &&
	    cfg(f, 0x100) != 0xffffffff)
		ATF_CHECK_EQ_MSG(size, 4096, "%s: %zu bytes", f->name, size);

	path_of(f, "config", path, sizeof(path));
	n = slurp(path, buf, sizeof(buf));
	ATF_REQUIRE_EQ_MSG((size_t)n, size, "%s: read %zd of %zu", path, n,
	    size);
	for (off = 0; off < size; off += 4) {
		memcpy(&w, buf + off, sizeof(w));
		v = cfg(f, off);
		if (v == le32toh(w))
			continue;
		/* Status bits come and go: once more.  */
		ATF_REQUIRE((fd = open(path, O_RDONLY)) != -1);
		ATF_REQUIRE_EQ(pread(fd, &w, sizeof(w), off),
		    (ssize_t)sizeof(w));
		close(fd);
		v = cfg(f, off);
		ATF_CHECK_EQ_MSG(le32toh(w), v, "%s: config at %#zx is %#x, "
		    "not %#x", f->name, off, le32toh(w), v);
	}

	/* From an odd place.  */
	ATF_REQUIRE((fd = open(path, O_RDONLY)) != -1);
	ATF_REQUIRE_EQ(pread(fd, &h, sizeof(h), 2), (ssize_t)sizeof(h));
	ATF_CHECK_EQ(le16toh(h), PCI_PRODUCT(f->id));
	ATF_CHECK_EQ(pread(fd, &h, sizeof(h), size), 0);
	close(fd);
}

/* Others than the superuser get the header's first 64 bytes.  */
static void
check_config_unprivileged(const struct func *f)
{
	uint8_t buf[PCI_EXTCONF_SIZE];
	char path[PATH_MAX];
	pid_t pid;
	ssize_t n;
	int status;

	path_of(f, "config", path, sizeof(path));
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		if (setgid(32766) == -1 || setuid(32767) == -1)
			_exit(2);
		n = slurp(path, buf, sizeof(buf));
		if (n == -1)
			_exit(3);
		if (n != (hdrtype(f) == PCI_HDRTYPE_PCB ? 128 : 64))
			_exit(4);
		if (buf[0] != (PCI_VENDOR(f->id) & 0xff) ||
		    buf[2] != (PCI_PRODUCT(f->id) & 0xff))
			_exit(5);
		_exit(0);
	}
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "%s: unprivileged read: status %#x", f->name, status);
}

ATF_TC_WITH_CLEANUP(config);
ATF_TC_HEAD(config, tc)
{

	atf_tc_set_md_var(tc, "descr", "config is the configuration space, "
	    "64 bytes of it for others than root");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(config, tc)
{
	unsigned i;

	setup();
	mount_sys();
	/* Where nobody else gets further than this directory.  */
	ATF_REQUIRE(chmod(".", 0755) == 0);
	for (i = 0; i < nfuncs; i++) {
		check_config(&funcs[i]);
		check_config_unprivileged(&funcs[i]);
	}
}
ATF_TC_CLEANUP(config, tc)
{

	unmount_sys();
}

/*
 * The tree of bridges
 */

ATF_TC_WITH_CLEANUP(tree);
ATF_TC_HEAD(tree, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "devices are below the bridges they are behind");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(tree, tc)
{
	const struct func *f, *p;
	char path[PATH_MAX], target[PATH_MAX], real[PATH_MAX],
	    root[PATH_MAX];
	char *parts[32], *s, *save;
	unsigned i, j, n, domain, busno, nnested = 0;
	ssize_t len;

	setup();
	mount_sys();
	ATF_REQUIRE(realpath(SYS "/devices", root) != NULL);

	for (i = 0; i < nfuncs; i++) {
		f = &funcs[i];
		snprintf(path, sizeof(path), DEVICES "/%s", f->name);
		len = readlink(path, target, sizeof(target) - 1);
		ATF_REQUIRE_MSG(len != -1, "%s: %s", path, strerror(errno));
		target[len] = '\0';
		ATF_CHECK_MSG(strncmp(target, "../../../devices/pci", 20) == 0,
		    "%s -> %s", path, target);
		ATF_REQUIRE(realpath(path, real) != NULL);
		ATF_REQUIRE_MSG(strncmp(real, root, strlen(root)) == 0,
		    "%s", real);

		n = 0;
		for (s = strtok_r(real + strlen(root), "/", &save); s != NULL;
		     s = strtok_r(NULL, "/", &save)) {
			ATF_REQUIRE(n < __arraycount(parts));
			parts[n++] = s;
		}
		ATF_REQUIRE_MSG(n >= 2, "%s: %s", f->name, target);
		ATF_REQUIRE_MSG(sscanf(parts[0], "pci%x:%x", &domain,
		    &busno) == 2, "%s", parts[0]);
		ATF_CHECK_EQ(domain, f->bus->domain);
		ATF_CHECK_STREQ(parts[n - 1], f->name);

		/* Each below a bridge that leads to its bus.  */
		for (j = 1; j < n; j++) {
			const struct func *c = func_named(parts[j]);

			ATF_REQUIRE_MSG(c != NULL, "%s: %s", f->name,
			    parts[j]);
			if (j == 1) {
				ATF_CHECK_MSG(c->bus->bus == busno,
				    "%s is in pci%04x:%02x", c->name, domain,
				    busno);
				continue;
			}
			p = func_named(parts[j - 1]);
			ATF_REQUIRE(p != NULL);
			ATF_CHECK_MSG(hdrtype(p) != PCI_HDRTYPE_DEVICE,
			    "%s is below %s, no bridge", c->name, p->name);
			ATF_CHECK_EQ_MSG((cfg(p, PCI_BRIDGE_BUS_REG) >> 8) &
			    0xff, c->bus->bus, "%s is below %s", c->name,
			    p->name);
		}
		if (n > 2)
			nnested++;
	}
	/* Every device behind a bridge is below it.  */
	for (i = 0; i < nfuncs; i++) {
		p = &funcs[i];
		if (hdrtype(p) != PCI_HDRTYPE_PPB)
			continue;
		for (j = 0; j < nfuncs; j++) {
			f = &funcs[j];
			if (f->bus->domain != p->bus->domain ||
			    f->bus->bus !=
			    ((cfg(p, PCI_BRIDGE_BUS_REG) >> 8) & 0xff) ||
			    f->bus->bus == p->bus->bus)
				continue;
			snprintf(path, sizeof(path), DEVICES "/%s/%s",
			    p->name, f->name);
			snprintf(target, sizeof(target), DEVICES "/%s",
			    f->name);
			ATF_CHECK_MSG(same_file(path, target),
			    "%s is not below %s", f->name, p->name);
		}
	}
	printf("%u functions, %u behind bridges\n", nfuncs, nnested);
}
ATF_TC_CLEANUP(tree, tc)
{

	unmount_sys();
}

/*
 * BARs
 */

#define	IORESOURCE_IO		0x00000100
#define	IORESOURCE_MEM		0x00000200
#define	IORESOURCE_PREFETCH	0x00002000
#define	IORESOURCE_MEM_64	0x00100000

static bool
power_of_two(uint64_t v)
{

	return v != 0 && (v & (v - 1)) == 0;
}

static void
check_resource(const struct func *f, unsigned *nio, unsigned *nmem)
{
	uint64_t start[7], end[7], flags[7], addr, size;
	const char *s;
	uint32_t reg, high;
	unsigned i, nbars, rom;
	int used;

	s = text(f, "resource");
	for (i = 0; i < 7; i++) {
		ATF_REQUIRE_MSG(sscanf(s, "0x%" SCNx64 " 0x%" SCNx64
		    " 0x%" SCNx64 "\n%n", &start[i], &end[i], &flags[i],
		    &used) == 3, "%s: resource:\n%s", f->name, s);
		s += used;
	}
	ATF_CHECK_EQ_MSG(*s, '\0', "%s: more resources", f->name);

	switch (hdrtype(f)) {
	case PCI_HDRTYPE_DEVICE:
		nbars = 6;
		rom = PCI_MAPREG_ROM;
		break;
	case PCI_HDRTYPE_PPB:
		nbars = 2;
		rom = 0x38;
		break;
	default:
		nbars = 1;
		rom = 0;
		break;
	}
	for (i = 0; i < 6; i++) {
		if (i >= nbars) {
			ATF_CHECK_MSG(end[i] == 0 && flags[i] == 0,
			    "%s: BAR %u of %u", f->name, i, nbars);
			continue;
		}
		reg = cfg(f, PCI_BAR(i));
		high = 0;
		if ((reg & PCI_MAPREG_TYPE_MASK) == PCI_MAPREG_TYPE_MEM &&
		    PCI_MAPREG_MEM_TYPE(reg) == PCI_MAPREG_MEM_TYPE_64BIT &&
		    i + 1 < nbars)
			high = cfg(f, PCI_BAR(i + 1));
		if (flags[i] == 0) {
			/* Not implemented: nothing in the register.  */
			ATF_CHECK_MSG(start[i] == 0 && end[i] == 0 &&
			    reg == 0, "%s: BAR %u is %#x but absent",
			    f->name, i, reg);
			continue;
		}
		size = end[i] - start[i] + 1;
		ATF_CHECK_MSG(power_of_two(size), "%s: BAR %u: size %#" PRIx64,
		    f->name, i, size);
		ATF_CHECK_MSG(start[i] % size == 0, "%s: BAR %u: %#" PRIx64
		    " of size %#" PRIx64, f->name, i, start[i], size);
		if (PCI_MAPREG_TYPE(reg) == PCI_MAPREG_TYPE_IO) {
			addr = PCI_MAPREG_IO_ADDR(reg);
			ATF_CHECK_MSG((flags[i] & (IORESOURCE_IO |
			    IORESOURCE_MEM)) == IORESOURCE_IO,
			    "%s: BAR %u: flags %#" PRIx64, f->name, i,
			    flags[i]);
			(*nio)++;
		} else {
			addr = (uint64_t)high << 32 | PCI_MAPREG_MEM_ADDR(reg);
			ATF_CHECK_MSG((flags[i] & (IORESOURCE_IO |
			    IORESOURCE_MEM)) == IORESOURCE_MEM &&
			    (flags[i] & 0xf) == (reg & 0xf),
			    "%s: BAR %u: flags %#" PRIx64 ", register %#x",
			    f->name, i, flags[i], reg);
			ATF_CHECK_EQ(!!(flags[i] & IORESOURCE_PREFETCH),
			    !!PCI_MAPREG_MEM_PREFETCHABLE(reg));
			ATF_CHECK_EQ(!!(flags[i] & IORESOURCE_MEM_64),
			    PCI_MAPREG_MEM_TYPE(reg) ==
			    PCI_MAPREG_MEM_TYPE_64BIT);
			(*nmem)++;
		}
		ATF_CHECK_EQ_MSG(start[i], addr, "%s: BAR %u at %#" PRIx64
		    ", not %#" PRIx64, f->name, i, start[i], addr);
		if (flags[i] & IORESOURCE_MEM_64) {
			/* The upper half is no BAR of its own.  */
			i++;
			ATF_CHECK_MSG(flags[i] == 0 && end[i] == 0,
			    "%s: BAR %u", f->name, i);
		}
	}
	if (rom != 0 && flags[6] != 0) {
		ATF_CHECK_MSG((flags[6] & IORESOURCE_MEM) != 0, "%s: ROM",
		    f->name);
		ATF_CHECK_EQ_MSG(start[6],
		    (uint64_t)PCI_MAPREG_ROM_ADDR(cfg(f, rom)), "%s: ROM at %#"
		    PRIx64, f->name, start[6]);
		ATF_CHECK_MSG(power_of_two(end[6] - start[6] + 1),
		    "%s: ROM size", f->name);
	} else if (rom != 0) {
		ATF_CHECK_MSG(PCI_MAPREG_ROM_ADDR(cfg(f, rom)) == 0,
		    "%s: ROM at %#x but absent", f->name, cfg(f, rom));
	}
}

ATF_TC_WITH_CLEANUP(resource);
ATF_TC_HEAD(resource, tc)
{

	atf_tc_set_md_var(tc, "descr", "resource has the BARs");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(resource, tc)
{
	unsigned i, nio = 0, nmem = 0;

	setup();
	mount_sys();
	for (i = 0; i < nfuncs; i++)
		check_resource(&funcs[i], &nio, &nmem);
	printf("%u I/O BARs, %u memory BARs\n", nio, nmem);
	ATF_CHECK_MSG(nio + nmem > 0, "no BAR at all");
}
ATF_TC_CLEANUP(resource, tc)
{

	unmount_sys();
}

/*
 * Drivers
 */

static void
check_driver(const struct func *f)
{
	char drv[64], link[64], path[PATH_MAX], dev[PATH_MAX],
	    back[PATH_MAX], want[96];
	const char *got;

	driver_of(f, drv, sizeof(drv));
	path_of(f, "driver", path, sizeof(path));
	link_name(path, link, sizeof(link));
	got = text(f, "uevent");
	/* A Linux driver bound there has its own name.  */
	ATF_CHECK_MSG(is_unit_of(drv, link) || has_drm(f),
	    "%s: driver link \"%s\", device \"%s\"", f->name, link, drv);
	if (link[0] == '\0') {
		ATF_CHECK_MSG(strstr(got, "DRIVER=") == NULL, "%s: %s",
		    f->name, got);
		return;
	}
	snprintf(want, sizeof(want), "DRIVER=%s\n", link);
	ATF_CHECK_MSG(strstr(got, want) != NULL, "%s: uevent:\n%s", f->name,
	    got);
	snprintf(back, sizeof(back), SYS "/bus/pci/drivers/%s", link);
	ATF_CHECK_MSG(same_file(path, back), "%s: %s", f->name, back);
	snprintf(back, sizeof(back), SYS "/bus/pci/drivers/%s/%s", link,
	    f->name);
	snprintf(dev, sizeof(dev), DEVICES "/%s", f->name);
	ATF_CHECK_MSG(same_file(back, dev), "%s", back);
}

ATF_TC_WITH_CLEANUP(drivers);
ATF_TC_HEAD(drivers, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "the driver links are as drvctl has the drivers");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(drivers, tc)
{
	unsigned i;

	setup();
	mount_sys();
	for (i = 0; i < nfuncs; i++)
		check_driver(&funcs[i]);
}
ATF_TC_CLEANUP(drivers, tc)
{

	unmount_sys();
}

/*
 * A driver goes and comes, while others read
 */

static int
drvlist(int drvctl, const char *name, char (*child)[16], size_t n)
{
	struct devlistargs a = { .l_childname = child, .l_children = n };

	strlcpy(a.l_devname, name, sizeof(a.l_devname));
	if (ioctl(drvctl, DRVLISTDEV, &a) == -1)
		return -1;
	return a.l_children;
}

/* Nothing is plugged into the xHCI controller of that name.  */
static bool
idle(int drvctl, const char *name)
{
	char usb[8][16], hub[8][16];
	int nusb, nhub, i, j;

	if ((nusb = drvlist(drvctl, name, usb, __arraycount(usb))) == -1)
		return false;
	for (i = 0; i < nusb && i < (int)__arraycount(usb); i++) {
		nhub = drvlist(drvctl, usb[i], hub, __arraycount(hub));
		for (j = 0; j < nhub && j < (int)__arraycount(hub); j++) {
			if (drvlist(drvctl, hub[j], NULL, 0) != 0)
				return false;
		}
	}
	return true;
}

static const struct func *
find_idle_xhci(int drvctl, char *name, size_t size)
{
	struct pciio_drvname dn;
	unsigned unit, i;

	for (unit = 0; unit < 16; unit++) {
		snprintf(name, size, "xhci%u", unit);
		if (!idle(drvctl, name))
			continue;
		for (i = 0; i < nfuncs; i++) {
			dn = (struct pciio_drvname){ .device = funcs[i].dev,
			    .function = funcs[i].func };
			if (ioctl(funcs[i].bus->fd, PCI_IOC_DRVNAME, &dn) == 0
			    && strcmp(dn.name, name) == 0)
				return &funcs[i];
		}
	}
	return NULL;
}

static int
rescan(int drvctl, int unit, unsigned dev, unsigned func)
{
	int locators[2] = { (int)dev, (int)func };
	struct devrescanargs a = {
		.ifattr = "pci",
		.numlocators = __arraycount(locators),
		.locators = locators,
	};

	snprintf(a.busname, sizeof(a.busname), "pci%d", unit);
	return ioctl(drvctl, DRVRESCANBUS, &a);
}

/*
 * Read all that sysfs has of the PCI devices over and over, until the
 * file stop is there.  What comes and goes may fail; nothing else may.
 */
static void __dead
reader(const char *name)
{
	static const char *const attrs[] = {
		"vendor", "device", "subsystem_vendor", "subsystem_device",
		"revision", "class", "irq", "resource", "config", "modalias",
		"numa_node", "enable", "power_state", "uevent",
	};
	static char buf[PCI_EXTCONF_SIZE];
	char path[PATH_MAX];
	struct dirent *de;
	unsigned i, seen = 0;
	struct stat st;
	DIR *dir;

	while (stat("stop", &st) == -1) {
		if ((dir = opendir(DEVICES)) == NULL)
			_exit(1);
		while ((de = readdir(dir)) != NULL) {
			if (de->d_name[0] == '.')
				continue;
			for (i = 0; i < __arraycount(attrs); i++) {
				snprintf(path, sizeof(path), DEVICES "/%s/%s",
				    de->d_name, attrs[i]);
				if (slurp(path, buf, sizeof(buf)) == -1 &&
				    errno != ENOENT && errno != ENODEV) {
					warn("%s", path);
					_exit(1);
				}
			}
			snprintf(path, sizeof(path),
			    DEVICES "/%.32s/driver/%.32s/vendor",
			    de->d_name, de->d_name);
			if (slurp(path, buf, sizeof(buf)) == -1) {
				if (errno != ENOENT && errno != ENODEV) {
					warn("%s", path);
					_exit(1);
				}
			} else if (strcmp(de->d_name, name) == 0) {
				seen++;
			}
		}
		closedir(dir);
	}
	_exit(seen != 0 ? 0 : 2);
}

/*
 * The standard attributes that no driver changes.  Not irq: attaching a
 * driver can map the interrupt, which may write where it was routed.
 */
static void
snapshot(const struct func *f, char *buf, size_t size)
{
	static const char *const attrs[] = {
		"vendor", "device", "subsystem_vendor", "subsystem_device",
		"revision", "class", "resource", "modalias",
		"numa_node",
	};
	unsigned i;

	buf[0] = '\0';
	for (i = 0; i < __arraycount(attrs); i++)
		strlcat(buf, text(f, attrs[i]), size);
}

ATF_TC_WITH_CLEANUP(detach);
ATF_TC_HEAD(detach, tc)
{

	atf_tc_set_md_var(tc, "descr", "a driver that is detached leaves its "
	    "device's attributes and takes its links, while they are read "
	    "(an xHCI controller with nothing plugged in is needed: "
	    "-device qemu-xhci)");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
	atf_tc_set_md_var(tc, "timeout", "600");
}
ATF_TC_BODY(detach, tc)
{
	static char before[8192], after[8192];
	const struct func *f;
	char name[16], drvdir[PATH_MAX], path[PATH_MAX], link[64];
	struct devdetachargs d;
	struct stat st;
	pid_t pid[3];
	unsigned i, n;
	int drvctl, status;
	FILE *fp;

	setup();
	mount_sys();
	ATF_REQUIRE((drvctl = open("/dev/drvctl", O_RDWR | O_CLOEXEC)) != -1);
	f = find_idle_xhci(drvctl, name, sizeof(name));
	if (f == NULL)
		atf_tc_skip("no xHCI controller with nothing plugged in");
	ATF_REQUIRE((fp = fopen("rescan", "w")) != NULL);
	fprintf(fp, "%d %u %u\n", f->bus->unit, f->dev, f->func);
	fclose(fp);

	snapshot(f, before, sizeof(before));
	path_of(f, "driver", path, sizeof(path));
	link_name(path, link, sizeof(link));
	ATF_REQUIRE_STREQ(link, "xhci");
	snprintf(drvdir, sizeof(drvdir), SYS "/bus/pci/drivers/xhci/%s",
	    f->name);
	ATF_REQUIRE(stat(drvdir, &st) == 0);

	for (n = 0; n < __arraycount(pid); n++) {
		ATF_REQUIRE((pid[n] = fork()) != -1);
		if (pid[n] == 0)
			reader(f->name);
	}
	for (i = 0; i < 20; i++) {
		d = (struct devdetachargs){ .devname = "" };
		strlcpy(d.devname, name, sizeof(d.devname));
		ATF_REQUIRE_MSG(ioctl(drvctl, DRVDETACHDEV, &d) == 0,
		    "detach %s: %s", name, strerror(errno));
		link_name(path, link, sizeof(link));
		ATF_CHECK_STREQ(link, "");
		ATF_CHECK_MSG(stat(drvdir, &st) == -1 && errno == ENOENT,
		    "%s is still there", drvdir);
		ATF_CHECK(strstr(text(f, "uevent"), "DRIVER=") == NULL);
		ATF_CHECK_STREQ(text(f, "enable"), "0\n");
		snapshot(f, after, sizeof(after));
		ATF_CHECK_STREQ(after, before);
		check_config(f);
		check_irq(f);

		ATF_REQUIRE_MSG(rescan(drvctl, f->bus->unit, f->dev,
		    f->func) == 0, "rescan: %s", strerror(errno));
		link_name(path, link, sizeof(link));
		ATF_REQUIRE_STREQ(link, "xhci");
		ATF_CHECK(stat(drvdir, &st) == 0);
		driver_of(f, link, sizeof(link));
		ATF_CHECK_STREQ(link, name);
		ATF_CHECK_STREQ(text(f, "enable"), "1\n");
		snapshot(f, after, sizeof(after));
		ATF_CHECK_STREQ(after, before);
		check_irq(f);
	}
	ATF_REQUIRE(close(open("stop", O_WRONLY | O_CREAT, 0644)) == 0);
	for (n = 0; n < __arraycount(pid); n++) {
		ATF_REQUIRE_EQ(waitpid(pid[n], &status, 0), pid[n]);
		ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
		    "reader %u: status %#x", n, status);
	}
}
ATF_TC_CLEANUP(detach, tc)
{
	unsigned dev, func;
	int unit, drvctl;
	FILE *fp;

	(void)close(open("stop", O_WRONLY | O_CREAT, 0644));
	if ((fp = fopen("rescan", "r")) != NULL) {
		if (fscanf(fp, "%d %u %u", &unit, &dev, &func) == 3 &&
		    (drvctl = open("/dev/drvctl", O_RDWR)) != -1) {
			/* EEXIST or nothing to do if it is there.  */
			(void)rescan(drvctl, unit, dev, func);
		}
		fclose(fp);
	}
	unmount_sys();
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, devices);
	ATF_TP_ADD_TC(tp, config);
	ATF_TP_ADD_TC(tp, tree);
	ATF_TP_ADD_TC(tp, resource);
	ATF_TP_ADD_TC(tp, drivers);
	ATF_TP_ADD_TC(tp, detach);
	return atf_no_error();
}
