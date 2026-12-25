/*	$NetBSD: efinet.c,v 1.3 2019/03/05 08:25:02 msaitoh Exp $	*/

/*-
 * Copyright (c) 2001 Doug Rabson
 * Copyright (c) 2002, 2006 Marcel Moolenaar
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>
#if 0
__FBSDID("$FreeBSD: head/stand/efi/libefi/efinet.c 321621 2017-07-27 15:06:34Z andrew $");
#endif

#include "efiboot.h"

#include <lib/libsa/net.h>
#include <lib/libsa/netif.h>

#include "efinet6.h"

#include <bootinfo.h>
#include "devopen.h"

#define ETHER_EXT_LEN	(ETHER_HDR_LEN + ETHER_CRC_LEN + ETHER_ALIGN)

#if defined(DEBUG) || defined(ARP_DEBUG) || defined(BOOTP_DEBUG) || \
    defined(NET_DEBUG) || defined(NETIF_DEBUG) || defined(NFS_DEBUG) || \
    defined(RARP_DEBUG) || defined(RPC_DEBUG)
int debug = 1;
#else
int debug = 0;
#endif

extern bool kernel_loaded;

struct efinetinfo {
	EFI_SIMPLE_NETWORK *net;
	bool bootdev;
	size_t pktbufsz;
	UINT8 *pktbuf;
	struct {
		int type;
		u_int tag;
	} bus;
};
static struct btinfo_netif bi_netif;

/*
 * Keeping the firmware off the interface.  The firmware's own network
 * stack (MNP) polls the interface from a timer event and takes whatever
 * it receives, so replies meant for the loader get lost, each costing a
 * protocol timeout.  Opening the interface exclusively would stop that,
 * but see efi_net_open().  Instead the loader runs at TPL_CALLBACK from
 * sending a request until it has its reply: the firmware's poll cannot
 * run then, while timer events and the keyboard (TPL_NOTIFY) keep
 * working.
 */
static EFI_TPL efinet_tpl;
static bool efinet_quiet;

/*
 * Timeouts: a timer event, armed once per wait and then only checked,
 * which costs less between two polls of the interface than reading a
 * clock.  Its resolution is 100 ns, fine enough for the millisecond
 * timeouts sendrecv() asks for (LIBSA_NET_MSEC).
 */
static EFI_EVENT efinet_timer;

static bool
efinet_timer_start(UINT64 usec)
{

	if (efinet_timer == NULL &&
	    EFI_ERROR(uefi_call_wrapper(BS->CreateEvent, 5, EVT_TIMER, 0,
	    NULL, NULL, &efinet_timer))) {
		efinet_timer = NULL;
		return false;
	}
	return !EFI_ERROR(uefi_call_wrapper(BS->SetTimer, 3, efinet_timer,
	    TimerRelative, usec * 10));	/* in units of 100 ns */
}

static bool
efinet_timer_expired(void)
{

	return uefi_call_wrapper(BS->CheckEvent, 1, efinet_timer) ==
	    EFI_SUCCESS;
}

static void
efinet_quiet_begin(void)
{

	if (!efinet_quiet) {
		efinet_tpl = uefi_call_wrapper(BS->RaiseTPL, 1, TPL_CALLBACK);
		efinet_quiet = true;
	}
}

static void
efinet_quiet_end(void)
{

	if (efinet_quiet) {
		efinet_quiet = false;
		uefi_call_wrapper(BS->RestoreTPL, 1, efinet_tpl);
	}
}

static int	efinet_match(struct netif *, void *);
static int	efinet_probe(struct netif *, void *);
static void	efinet_init(struct iodesc *, void *);
static int	efinet_get(struct iodesc *, void *, size_t, saseconds_t);
static int	efinet_put(struct iodesc *, void *, size_t);
static void	efinet_end(struct netif *);
static int	efinet_multicast(struct iodesc *,
		    const u_char (*)[ETHER_ADDR_LEN], u_int);

struct netif_driver efinetif = {
	.netif_bname = "net",
	.netif_match = efinet_match,
	.netif_probe = efinet_probe,
	.netif_init = efinet_init,
	.netif_get = efinet_get,
	.netif_put = efinet_put,
	.netif_end = efinet_end,
	.netif_ifs = NULL,
	.netif_nifs = 0,
	.netif_multicast = efinet_multicast
};

#ifdef EFINET_DEBUG
static void
dump_mode(EFI_SIMPLE_NETWORK_MODE *mode)
{
	int i;

	printf("State                 = %x\n", mode->State);
	printf("HwAddressSize         = %u\n", mode->HwAddressSize);
	printf("MediaHeaderSize       = %u\n", mode->MediaHeaderSize);
	printf("MaxPacketSize         = %u\n", mode->MaxPacketSize);
	printf("NvRamSize             = %u\n", mode->NvRamSize);
	printf("NvRamAccessSize       = %u\n", mode->NvRamAccessSize);
	printf("ReceiveFilterMask     = %x\n", mode->ReceiveFilterMask);
	printf("ReceiveFilterSetting  = %u\n", mode->ReceiveFilterSetting);
	printf("MaxMCastFilterCount   = %u\n", mode->MaxMCastFilterCount);
	printf("MCastFilterCount      = %u\n", mode->MCastFilterCount);
	printf("MCastFilter           = {");
	for (i = 0; i < mode->MCastFilterCount; i++)
		printf(" %s", ether_sprintf(mode->MCastFilter[i].Addr));
	printf(" }\n");
	printf("CurrentAddress        = %s\n",
	    ether_sprintf(mode->CurrentAddress.Addr));
	printf("BroadcastAddress      = %s\n",
	    ether_sprintf(mode->BroadcastAddress.Addr));
	printf("PermanentAddress      = %s\n",
	    ether_sprintf(mode->PermanentAddress.Addr));
	printf("IfType                = %u\n", mode->IfType);
	printf("MacAddressChangeable  = %d\n", mode->MacAddressChangeable);
	printf("MultipleTxSupported   = %d\n", mode->MultipleTxSupported);
	printf("MediaPresentSupported = %d\n", mode->MediaPresentSupported);
	printf("MediaPresent          = %d\n", mode->MediaPresent);
}
#endif

static int
efinet_match(struct netif *nif, void *machdep_hint)
{
	struct devdesc *dev = machdep_hint;

	if (dev->d_unit != nif->nif_unit)
		return 0;

	return 1;
}

static int
efinet_probe(struct netif *nif, void *machdep_hint)
{

	return 0;
}

static int
efinet_put(struct iodesc *desc, void *pkt, size_t len)
{
	struct netif *nif = desc->io_netif;
	struct efinetinfo *eni = nif->nif_devdata;
	EFI_SIMPLE_NETWORK *net;
	EFI_STATUS status;
	void *buf;

	if (eni == NULL)
		return -1;
	net = eni->net;

	efinet_quiet_begin();	/* until efinet_get() has the reply */
	status = uefi_call_wrapper(net->Transmit, 7, net, 0, (UINTN)len, pkt, NULL,
	    NULL, NULL);
	if (EFI_ERROR(status))
		goto fail;

	/*
	 * Wait for the buffer to be transmitted, but not forever: an
	 * interface that never hands it back (no link, a stuck driver)
	 * would otherwise hang the loader; the protocols above retry.
	 */
	if (!efinet_timer_start(2 * 1000 * 1000))
		goto fail;
	do {
		buf = NULL;	/* XXX Is this needed? */
		status = uefi_call_wrapper(net->GetStatus, 3, net, NULL, &buf);
		/*
		 * XXX EFI1.1 and the E1000 card returns a different
		 * address than we gave.  Sigh.
		 */
	} while (!EFI_ERROR(status) && buf == NULL && !efinet_timer_expired());
	if (buf == NULL || EFI_ERROR(status))
		goto fail;
	return len;

fail:
	efinet_quiet_end();	/* no reply to wait for */
	return -1;
}

static int
efinet_get(struct iodesc *desc, void *pkt, size_t len, saseconds_t timeout)
{
	struct netif *nif = desc->io_netif;
	struct efinetinfo *eni = nif->nif_devdata;
	EFI_SIMPLE_NETWORK *net;
	EFI_STATUS status;
	UINTN bufsz, rsz;
	char *buf, *ptr;
	int ret = -1;

	if (eni == NULL)
		return -1;
	net = eni->net;

	if (eni->pktbufsz < net->Mode->MaxPacketSize + ETHER_EXT_LEN) {
		bufsz = net->Mode->MaxPacketSize + ETHER_EXT_LEN;
		buf = alloc(bufsz);
		if (buf == NULL)
			return -1;
		dealloc(eni->pktbuf, eni->pktbufsz);
		eni->pktbufsz = bufsz;
		eni->pktbuf = buf;
	}
	ptr = eni->pktbuf + ETHER_ALIGN;

	efinet_quiet_begin();
#ifdef LIBSA_NET_MSEC
	if (!efinet_timer_start((UINT64)timeout * 1000)) {	/* in ms */
#else
	if (!efinet_timer_start((UINT64)timeout * 1000 * 1000)) {
#endif
		efinet_quiet_end();
		return -1;
	}
	while (!efinet_timer_expired()) {
		rsz = eni->pktbufsz;
		status = uefi_call_wrapper(net->Receive, 7, net, NULL, &rsz, ptr,
		    NULL, NULL, NULL);
		if (!EFI_ERROR(status)) {
			rsz = uimin(rsz, len);
			memcpy(pkt, ptr, rsz);
			ret = (int)rsz;
			break;
		}
		if (status != EFI_NOT_READY)
			break;
	}
	efinet_quiet_end();

	return ret;
}

static void
efinet_init(struct iodesc *desc, void *machdep_hint)
{
	struct netif *nif = desc->io_netif;
	struct efinetinfo *eni;
	EFI_SIMPLE_NETWORK *net;
	EFI_STATUS status;
	UINT32 mask;

	if (nif->nif_driver->netif_ifs[nif->nif_unit].dif_unit < 0) {
		printf("Invalid network interface %d\n", nif->nif_unit);
		return;
	}

	eni = nif->nif_driver->netif_ifs[nif->nif_unit].dif_private;
	nif->nif_devdata = eni;
	net = eni->net;
	if (net->Mode->State == EfiSimpleNetworkStopped) {
		status = uefi_call_wrapper(net->Start, 1, net);
		if (EFI_ERROR(status)) {
			printf("net%d: cannot start interface (status=%"
			    PRIxMAX ")\n", nif->nif_unit, (uintmax_t)status);
			return;
		}
	}

	if (net->Mode->State != EfiSimpleNetworkInitialized) {
		status = uefi_call_wrapper(net->Initialize, 3, net, 0, 0);
		if (EFI_ERROR(status)) {
			printf("net%d: cannot init. interface (status=%"
			    PRIxMAX ")\n", nif->nif_unit, (uintmax_t)status);
			return;
		}
	}

	mask = EFI_SIMPLE_NETWORK_RECEIVE_UNICAST |
	    EFI_SIMPLE_NETWORK_RECEIVE_BROADCAST;

	status = uefi_call_wrapper(net->ReceiveFilters, 6, net, mask, 0, FALSE,
	    0, NULL);
	if (EFI_ERROR(status)) {
		printf("net%d: cannot set rx. filters (status=%" PRIxMAX ")\n",
		    nif->nif_unit, (uintmax_t)status);
		return;
	}

	if (!kernel_loaded) {
		bi_netif.bus = eni->bus.type;
		bi_netif.addr.tag = eni->bus.tag;
		/*
		 * The interface's own address, as its kernel driver reads
		 * it: not the current one, which firmware may have set (a
		 * dock's MAC address pass-through), unless that is all
		 * the firmware gives.
		 */
		if (net->Mode->HwAddressSize == sizeof(bi_netif.hwaddr)) {
			static const uint8_t zero[sizeof(bi_netif.hwaddr)];
			const void *a = &net->Mode->PermanentAddress;

			if (memcmp(a, zero, sizeof(zero)) == 0)
				a = &net->Mode->CurrentAddress;
			memcpy(bi_netif.hwaddr, a, sizeof(bi_netif.hwaddr));
			bi_netif.hwaddr_valid = 1;
		}
		snprintf(bi_netif.ifname, sizeof(bi_netif.ifname), "net%d",
		    nif->nif_unit);
		BI_ADD(&bi_netif, BTINFO_NETIF, sizeof(bi_netif));
	}

#ifdef EFINET_DEBUG
	dump_mode(net->Mode);
#endif

	memcpy(desc->myea, net->Mode->CurrentAddress.Addr, 6);
	desc->xid = 1;
}

static int
efinet_multicast(struct iodesc *desc, const u_char (*ea)[ETHER_ADDR_LEN],
    u_int n)
{
	struct netif *nif = desc->io_netif;
	struct efinetinfo *eni = nif->nif_devdata;

	return eni == NULL ? -1 : efi_net6_multicast(eni->net, ea, n);
}

static void
efinet_end(struct netif *nif)
{
	struct efinetinfo *eni = nif->nif_devdata;
	EFI_SIMPLE_NETWORK *net;

	if (eni == NULL)
		return;
	net = eni->net;

	efinet_quiet_end();
	if (efinet_timer != NULL) {
		uefi_call_wrapper(BS->CloseEvent, 1, efinet_timer);
		efinet_timer = NULL;
	}
	uefi_call_wrapper(net->Shutdown, 1, net);
}

/*
 * Ask the firmware where the interface's PCI function is.  The device
 * path names the function only relative to the bridges above it
 * (PciRoot(0)/Pci(1,2)/Pci(0,0) for a NIC behind a root port), so the
 * bus the kernel sees cannot be read from the path itself.
 */
static bool
efi_net_pci_location(struct efinetinfo *eni, EFI_DEVICE_PATH *dp0)
{
	EFI_DEVICE_PATH *dp = dp0;
	EFI_PCI_IO *pciio;
	EFI_HANDLE h;
	EFI_STATUS status;
	UINTN seg, bus, dev, func;

	status = uefi_call_wrapper(BS->LocateDevicePath, 3, &PciIoProtocol,
	    &dp, &h);
	if (EFI_ERROR(status))
		return false;
	status = uefi_call_wrapper(BS->HandleProtocol, 3, h, &PciIoProtocol,
	    (void **)&pciio);
	if (EFI_ERROR(status))
		return false;
	status = uefi_call_wrapper(pciio->GetLocation, 5, pciio, &seg, &bus,
	    &dev, &func);
	if (EFI_ERROR(status) || seg != 0)
		return false;

	eni->bus.type = BI_BUS_PCI;
	eni->bus.tag = (bus & 0xff) << 8;
	eni->bus.tag |= (dev & 0x1f) << 3;
	eni->bus.tag |= func & 0x7;
	return true;
}

static bool
efi_net_pci_probe(struct efinetinfo *eni, EFI_DEVICE_PATH *dp, EFI_DEVICE_PATH *pdp)
{
	PCI_DEVICE_PATH *pci = (PCI_DEVICE_PATH *)dp;
	int bus = -1;

	if (pdp != NULL &&
	    DevicePathType(pdp) == ACPI_DEVICE_PATH &&
	    (DevicePathSubType(pdp) == ACPI_DP ||
	     DevicePathSubType(pdp) == EXPANDED_ACPI_DP)) {
		ACPI_HID_DEVICE_PATH *acpi = (ACPI_HID_DEVICE_PATH *)pdp;
		/* PCI root bus */
		if (acpi->HID == EISA_PNP_ID(0x0A08) ||
		    acpi->HID == EISA_PNP_ID(0x0A03)) {
			bus = acpi->UID;
		}
	}
	if (bus < 0)
		return false;

	eni->bus.type = BI_BUS_PCI;
	eni->bus.tag = (bus & 0xff) << 8;
	eni->bus.tag |= (pci->Device & 0x1f) << 3;
	eni->bus.tag |= pci->Function & 0x7;
	return true;
}

/*
 * The interface's Simple Network Protocol, if usable.  It is shared with
 * the firmware (see efinet_quiet_begin()): opening it exclusively would
 * make the firmware disconnect its drivers from the card, which some
 * firmware does slowly, by reinstalling the protocol or by resetting the
 * machine.  Skip interfaces whose mode data cannot be right rather than
 * size buffers from it.
 */
static EFI_SIMPLE_NETWORK *
efi_net_open(EFI_HANDLE h, UINTN idx)
{
	EFI_SIMPLE_NETWORK *net;
	EFI_STATUS status;

	status = uefi_call_wrapper(BS->HandleProtocol, 3, h,
	    &SimpleNetworkProtocol, (void **)&net);
	if (EFI_ERROR(status) || net == NULL || net->Mode == NULL)
		return NULL;

	if (net->Mode->MaxPacketSize < ETHER_MIN_LEN - ETHER_CRC_LEN ||
	    net->Mode->MaxPacketSize > 65536 ||
	    net->Mode->HwAddressSize == 0 ||
	    net->Mode->HwAddressSize > sizeof(net->Mode->CurrentAddress)) {
		printf("Network interface %" PRIuMAX " has bad mode data "
		    "(packet size %" PRIuMAX ", address size %" PRIuMAX
		    "); skipped\n", (uintmax_t)idx,
		    (uintmax_t)net->Mode->MaxPacketSize,
		    (uintmax_t)net->Mode->HwAddressSize);
		return NULL;
	}
	return net;
}

void
efi_net_probe(void)
{
	struct efinetinfo *enis;
	struct netif_dif *dif;
	struct netif_stats *stats;
	EFI_DEVICE_PATH *dp0, *dp, *pdp;
	EFI_SIMPLE_NETWORK *net;
	EFI_HANDLE *handles;
	EFI_STATUS status;
	UINTN i, nhandles;
	int nifs;
	bool found;

	status = LibLocateHandle(ByProtocol, &SimpleNetworkProtocol, NULL,
	    &nhandles, &handles);
	if (EFI_ERROR(status) || nhandles == 0)
		return;

	enis = alloc(nhandles * sizeof(*enis));
	if (enis == NULL)
		return;
	memset(enis, 0, nhandles * sizeof(*enis));

	nifs = 0;
	for (i = 0; i < nhandles; i++) {
		status = uefi_call_wrapper(BS->HandleProtocol, 3, handles[i],
		    &DevicePathProtocol, (void **)&dp0);
		if (EFI_ERROR(status))
			continue;

		found = false;
		for (dp = dp0; !IsDevicePathEnd(dp); dp = NextDevicePathNode(dp)) {
			if (DevicePathType(dp) == MESSAGING_DEVICE_PATH &&
			    DevicePathSubType(dp) == MSG_MAC_ADDR_DP) {
				found = true;
				break;
			}
		}
		if (!found)
			continue;

		net = efi_net_open(handles[i], i);
		if (net == NULL)
			continue;

		found = false;
		for (pdp = NULL, dp = dp0;
		    !IsDevicePathEnd(dp);
		    pdp = dp, dp = NextDevicePathNode(dp)) {
			if (DevicePathType(dp) == HARDWARE_DEVICE_PATH) {
				if (DevicePathSubType(dp) == HW_PCI_DP)
					found = efi_net_pci_location(
					    &enis[nifs], dp0) ||
					    efi_net_pci_probe(&enis[nifs],
					    dp, pdp);
				break;
			}
		}
		if (found) {
			enis[nifs].net = net;
			enis[nifs].bootdev = efi_pxe_match_booted_interface(
			    &net->Mode->CurrentAddress, net->Mode->HwAddressSize);
			enis[nifs].pktbufsz = net->Mode->MaxPacketSize +
			    ETHER_EXT_LEN;
			enis[nifs].pktbuf = alloc(enis[nifs].pktbufsz);
			if (enis[nifs].pktbuf == NULL) {
				while (nifs-- > 0)
					dealloc(enis[nifs].pktbuf,
					    enis[nifs].pktbufsz);
				dealloc(enis, nhandles * sizeof(*enis));
				FreePool(handles);
				return;
			}
			nifs++;
		}
	}

	FreePool(handles);

	if (nifs == 0)
		return;

	efinetif.netif_ifs = alloc(nifs * sizeof(*dif));
	stats = alloc(nifs * sizeof(*stats));
	if (efinetif.netif_ifs == NULL || stats == NULL) {
		if (efinetif.netif_ifs != NULL) {
			dealloc(efinetif.netif_ifs, nifs * sizeof(*dif));
			efinetif.netif_ifs = NULL;
		}
		if (stats != NULL)
			dealloc(stats, nifs * sizeof(*stats));
		for (i = 0; i < nifs; i++)
			dealloc(enis[i].pktbuf, enis[i].pktbufsz);
		dealloc(enis, nhandles * sizeof(*enis));
		return;
	}
	memset(efinetif.netif_ifs, 0, nifs * sizeof(*dif));
	memset(stats, 0, nifs * sizeof(*stats));
	efinetif.netif_nifs = nifs;

	for (i = 0; i < nifs; i++) {
		dif = &efinetif.netif_ifs[i];
		dif->dif_unit = i;
		dif->dif_nsel = 1;
		dif->dif_stats = &stats[i];
		dif->dif_private = &enis[i];
	}
}

void
efi_net_show(void)
{
	const struct netif_dif *dif;
	const struct efinetinfo *eni;
	EFI_SIMPLE_NETWORK *net;
	int i;

	for (i = 0; i < efinetif.netif_nifs; i++) {
		dif = &efinetif.netif_ifs[i];
		eni = dif->dif_private;
		net = eni->net;

		printf("net net%d", dif->dif_unit);
		if (net->Mode != NULL) {
			for (UINT32 x = 0; x < net->Mode->HwAddressSize; x++) {
				printf("%c%02x", x == 0 ? ' ' : ':',
				    net->Mode->CurrentAddress.Addr[x]);
			}
		}
		if (eni->bus.type == BI_BUS_PCI) {
			printf(" pci%d,%d,%d", (eni->bus.tag >> 8) & 0xff,
			    (eni->bus.tag >> 3) & 0x1f, eni->bus.tag & 0x7);
		}
		if (eni->bootdev)
			printf(" pxeboot");
		printf("\n");
	}
}

int
efi_net_get_booted_interface_unit(void)
{
	const struct netif_dif *dif;
	const struct efinetinfo *eni;
	int i;

	for (i = 0; i < efinetif.netif_nifs; i++) {
		dif = &efinetif.netif_ifs[i];
		eni = dif->dif_private;
		if (eni->bootdev)
			return dif->dif_unit;
	}
	return -1;
}
