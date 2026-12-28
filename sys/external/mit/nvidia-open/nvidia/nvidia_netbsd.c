/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * nvidia: NVIDIA's open kernel module, attached through the drm2 Linux
 * layer's PCI driver bridge (as nouveau_netbsd.c).
 */
#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/conf.h>
#include <sys/device.h>
#include <sys/module.h>
#include <dev/firmload.h>
#include <dev/pci/pcivar.h>
#include <dev/wscons/wsconsio.h>
#include <dev/wscons/wsdisplayvar.h>
#include <linux/aperture.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/pci.h>
#include <linux/static_init_netbsd.h>
#include <linux/workqueue.h>

#define	NV_LINUX_MAJOR	195

static int	nvidia_match(device_t, cfdata_t, void *);
static void	nvidia_attach(device_t, device_t, void *);
static int	nvidia_detach(device_t, int);

void nv_pci_handles_free(void);
int nv_glue_remove(struct pci_dev *, void (*)(struct pci_dev *));
void nv_glue_quiesce(struct pci_dev *);
void nv_sensors_attach(struct pci_dev *);
void nvidia_user_add(struct module *);
void nvidia_user_remove(struct module *);
CFATTACH_DECL3_NEW(nvidia, sizeof(struct linux_pci_softc),
    nvidia_match, nvidia_attach, nvidia_detach,
    NULL, NULL, NULL, DVF_DETACH_SHUTDOWN);

/*
 * The driver does its own locking, and starting the card takes seconds:
 * keep the big lock free meanwhile, or every driver that still needs it
 * (interrupt handlers too) stands still.
 */
extern struct pci_driver nv_pci_driver;
static int (*nv_probe)(struct pci_dev *, const struct pci_device_id *);
static void (*nv_shutdown)(struct pci_dev *);

static int
nvidia_probe_unlocked(struct pci_dev *pdev, const struct pci_device_id *id)
{
	int error, n;

	KERNEL_UNLOCK_ALL(NULL, &n);
	error = (*nv_probe)(pdev, id);
	if (error == 0)
		nv_sensors_attach(pdev);
	KERNEL_LOCK(n, NULL);
	return error;
}

/*
 * Who uses the card.  NVIDIA's remove waits until nobody does, without
 * end, and a program that cannot go would keep the machine from going
 * down.  So it is only called when nobody can be there: when no file of
 * this module or of the ones on top of it is open, and none can be opened
 * (linux_module_stop).  That also covers what nvidia_drm and
 * nvidia_modeset wait for in their part of the removal: locks, and
 * system calls of programs that have their devices open.
 *
 * The modules on top register here.  All under the big lock, which
 * loading and unloading a module does not hold.
 */
static struct nvidia_user {
	struct module	*nu_module;
	bool		nu_stopped;
} nvidia_users[4];
static bool nvidia_unloading;	/* our own module is stopped already */
static bool nvidia_abandon;	/* forced, but in use */

void
nvidia_user_add(struct module *m)
{
	unsigned i;

	KERNEL_LOCK(1, NULL);
	for (i = 0; i < __arraycount(nvidia_users); i++) {
		if (nvidia_users[i].nu_module == NULL) {
			nvidia_users[i].nu_module = m;
			nvidia_users[i].nu_stopped = false;
			break;
		}
	}
	if (i == __arraycount(nvidia_users))
		panic("nvidia: too many modules on top");
	KERNEL_UNLOCK_ONE(NULL);
}

void
nvidia_user_remove(struct module *m)
{
	unsigned i;

	KERNEL_LOCK(1, NULL);
	for (i = 0; i < __arraycount(nvidia_users); i++)
		if (nvidia_users[i].nu_module == m)
			nvidia_users[i].nu_module = NULL;
	KERNEL_UNLOCK_ONE(NULL);
}

static void
nvidia_unstop(void)
{
	unsigned i;

	KASSERT(KERNEL_LOCKED_P());
	for (i = 0; i < __arraycount(nvidia_users); i++) {
		if (nvidia_users[i].nu_stopped) {
			nvidia_users[i].nu_stopped = false;
			linux_module_unstop(nvidia_users[i].nu_module);
		}
	}
}

/* No more opens from now on; or EBUSY, if something is open.  */
static int
nvidia_stop(void)
{
	struct nvidia_user *nu;
	unsigned i;

	KASSERT(KERNEL_LOCKED_P());
	for (i = 0; i < __arraycount(nvidia_users); i++) {
		nu = &nvidia_users[i];
		if (nu->nu_module == NULL ||
		    (nu->nu_module == THIS_MODULE && nvidia_unloading))
			continue;
		if (nu->nu_stopped || linux_module_stop(nu->nu_module) != 0) {
			/* Do not undo what another thread has stopped.  */
			while (i-- > 0) {
				nu = &nvidia_users[i];
				if (nu->nu_stopped) {
					nu->nu_stopped = false;
					linux_module_unstop(nu->nu_module);
				}
			}
			return EBUSY;
		}
		nu->nu_stopped = true;
	}
	return 0;
}

/*
 * The same when the machine goes down.  The programs have just been
 * killed, and their files are closed in the background: give them a
 * second, once.
 */
static int
nvidia_stop_shutdown(void)
{
	static int tries = 10;
	int error;

	while ((error = nvidia_stop()) != 0 && tries > 0) {
		tries--;
		kpause("nvusers", false, mstohz(100), NULL);
	}
	return error;
}

static int
nvidia_tryremove(struct pci_dev *pdev)
{

	if (nvidia_abandon) {
		nv_glue_quiesce(pdev);
		return EBUSY;
	}
	return nv_glue_remove(pdev, nv_shutdown);
}

/*
 * The last call before power-off or restart, for a card that is still
 * attached: its detach was refused, or not tried (reboot -n).
 */
static void
nvidia_shutdown(struct pci_dev *pdev)
{
	int error;

	if (pci_get_drvdata(pdev) == NULL)
		return;
	KERNEL_LOCK(1, NULL);
	error = nvidia_stop_shutdown();
	KERNEL_UNLOCK_ONE(NULL);
	/* No nvidia_unstop: nobody shall open it any more.  */
	if (error == 0)
		error = nv_glue_remove(pdev, nv_shutdown);
	if (error != 0)
		nv_glue_quiesce(pdev);
}

/*
 * The driver runs cards with a system processor (GSP), from Turing on,
 * and starts nothing without the firmware for it.  Its probe finds that
 * out late, when it has the card and the console is gone.  So look
 * first: a card that cannot be started stays with genfb(4), and free
 * for nouveau(4).
 */
#define	NV_FIRST_GSP	0x1e02		/* TU102 */
#define	NV_FIRST_GA10X	0x2200		/* TU10x, TU11x and GA100 are below */

/* As in nv.h, which does not mix with our headers.  */
uint8_t rm_is_supported_pci_device(uint8_t, uint8_t, uint16_t, uint16_t,
    uint16_t, uint16_t, uint8_t);

static bool
nvidia_firmware_present(uint16_t device)
{
	static uint16_t told[8];	/* say it once for each kind of card */
	static const char *const kinds[] = { "gsp", "ucodes" };
	const char *family = device < NV_FIRST_GA10X ? "tu10x" : "ga10x";
	firmware_handle_t fh;
	char name[64];
	bool present = true, quiet = false;
	unsigned i;
	int error;

	for (i = 0; i < __arraycount(told) && told[i] != 0; i++)
		if (told[i] == device)
			quiet = true;
	for (unsigned k = 0; k < __arraycount(kinds); k++) {
		snprintf(name, sizeof(name), "%s/%s_%s.bin",
		    NV_VERSION_STRING, kinds[k], family);
		error = firmware_open("nvidia", name, &fh);
		if (error == 0) {
			firmware_close(fh);
			continue;
		}
		present = false;
		if (!quiet)
			printf("nvidia: card 10de:%04x: cannot open firmware "
			    "/libdata/firmware/nvidia/%s (error %d)\n",
			    device, name, error);
	}
	if (!present && !quiet) {
		printf("nvidia: card 10de:%04x is left alone until these "
		    "files are there; see nvidia(4)\n", device);
		if (i < __arraycount(told))
			told[i] = device;
	}
	return present;
}

static bool
nvidia_accept(uint16_t vendor, uint16_t device, uint16_t subvendor,
    uint16_t subdevice, uint32_t class)
{

	return device >= NV_FIRST_GSP &&
	    rm_is_supported_pci_device(class >> 16, class >> 8, vendor,
		device, subvendor, subdevice, false) &&
	    nvidia_firmware_present(device);
}

static int
nvidia_match(device_t parent, cfdata_t cf, void *aux)
{
	return linux_pci_driver_match("nvidia", aux) ? 7 : 0;
}

static void
nvidia_attach(device_t parent, device_t self, void *aux)
{
	linux_pci_driver_attach(self, "nvidia", aux);
}

static int
nvidia_detach(device_t self, int flags)
{
	struct linux_pci_softc *sc = device_private(self);
	int error;

	if (!sc->lps_probed)
		return linux_pci_driver_detach(self, flags);
	if (flags & DETACH_SHUTDOWN)
		error = nvidia_stop_shutdown();
	else
		error = nvidia_stop();
	if (error != 0 && (flags & DETACH_FORCE) == 0) {
		/* At shutdown nvidia_shutdown comes later.  */
		aprint_normal_dev(self, "in use, not detached\n");
		return error;
	}
	nvidia_abandon = error != 0;
	error = linux_pci_driver_detach(self, flags);
	nvidia_abandon = false;
	nvidia_unstop();
	return error;
}

static int
nvidia_cdev_open(dev_t dev, int flags, int fmt, struct lwp *l)
{
	return linux_chrdev_open(NV_LINUX_MAJOR,
	    makedev(NV_LINUX_MAJOR, minor(dev)), flags);
}

static const struct cdevsw nvidia_cdevsw = {
	.d_open = nvidia_cdev_open, .d_close = noclose, .d_read = noread,
	.d_write = nowrite, .d_ioctl = noioctl, .d_stop = nostop,
	.d_tty = notty, .d_poll = nopoll, .d_mmap = nommap,
	.d_kqfilter = nokqfilter, .d_discard = nodiscard,
	.d_flag = D_OTHER | D_MPSAFE,
};

MODULE(MODULE_CLASS_DRIVER, nvidia, "drmkms_linux,drmkms");

#include "ioconf.c"

static int
nvidia_modcmd(modcmd_t cmd, void *arg)
{
	static int bmajor = -1, cmajor = -1;
	bool console;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		nv_probe = nv_pci_driver.probe;
		nv_shutdown = nv_pci_driver.shutdown;
		nv_pci_driver.probe = nvidia_probe_unlocked;
		nv_pci_driver.remove = NULL;
		nv_pci_driver.nb_tryremove = nvidia_tryremove;
		nv_pci_driver.shutdown = nvidia_shutdown;
		nv_pci_driver.nb_accept = nvidia_accept;
		nvidia_user_add(THIS_MODULE);
		LINUX_STATIC_INIT_RUN();
		error = LINUX_INITCALLS_RUN();
		if (error)
			goto fail0;
		error = devsw_attach("nvidia", NULL, &bmajor, &nvidia_cdevsw, &cmajor);
		if (error)
			goto fail1;
		aprint_normal("nvidia: character major %d\n", cmajor);
		console = linux_pci_evict_firmware_fb("nvidia");
		error = config_init_component(cfdriver_ioconf_nvidia,
		    cfattach_ioconf_nvidia, cfdata_ioconf_nvidia);
		if (error == 0) {
			/*
			 * The firmware's console went, now or when the
			 * driver was loaded before, and only nvidia_drm can
			 * draw a new one.
			 */
			if (console || wsdisplay_cnparked())
				(void)module_load_later("nvidia_drm");
			return 0;
		}
		devsw_detach(NULL, &nvidia_cdevsw);
fail1:		LINUX_EXITCALLS_RUN();
		flush_scheduled_work();
fail0:		LINUX_STATIC_FINI_RUN();
		nvidia_user_remove(THIS_MODULE);
		return error;
	case MODULE_CMD_FINI:
		error = linux_module_stop(THIS_MODULE);
		if (error) {
			printf("%s: in use, %d references\n", KBUILD_MODNAME,
			    linux_module_refcount(THIS_MODULE));
			return error;
		}
		nvidia_unloading = true;
		error = config_fini_component(cfdriver_ioconf_nvidia,
		    cfattach_ioconf_nvidia, cfdata_ioconf_nvidia);
		if (error) {
			nvidia_unloading = false;
			linux_module_unstop(THIS_MODULE);
			return error;
		}
		devsw_detach(NULL, &nvidia_cdevsw);
		LINUX_EXITCALLS_RUN();
		/*
		 * Freeing system memory leaves a work item behind that drops
		 * the reference to the process (nv_account_mm_free).  It runs
		 * our code: wait for it.
		 */
		flush_scheduled_work();
		nv_pci_handles_free();
		LINUX_STATIC_FINI_RUN();
		return 0;
	default:
		return ENOTTY;
	}
}
