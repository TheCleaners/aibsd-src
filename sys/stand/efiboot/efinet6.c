/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Network boot over IPv6 for the UEFI loaders: what the firmware knows,
 * and which of IPv4 and IPv6 to go on with.
 */

#include <sys/param.h>
#include <sys/socket.h>
#include <net/if.h>
#include <net/if_ether.h>
#include <netinet/in.h>
#include <netinet/in_systm.h>

/* Of the loader this is compiled into, not of this directory. */
#include <efiboot.h>

#include <lib/libsa/net.h>
#include <lib/libsa/bootp.h>
#include <lib/libsa/net6.h>

#include <efinet6.h>

static bool efi_net6_booted;	/* this loader came over IPv6 */

/*
 * Receive these Ethernet groups.  An interface that can filter only so
 * many, or none, is told to take all: libsa drops what is not for us.
 */
int
efi_net6_multicast(EFI_SIMPLE_NETWORK *net,
    const u_char (*ea)[ETHER_ADDR_LEN], u_int n)
{
	const UINT32 can = net->Mode->ReceiveFilterMask;
	const UINT32 mask = EFI_SIMPLE_NETWORK_RECEIVE_UNICAST |
	    EFI_SIMPLE_NETWORK_RECEIVE_BROADCAST;
	EFI_MAC_ADDRESS mac[4];
	EFI_STATUS status;
	u_int i;

	if ((can & EFI_SIMPLE_NETWORK_RECEIVE_MULTICAST) != 0 &&
	    n <= net->Mode->MaxMCastFilterCount && n <= __arraycount(mac)) {
		memset(mac, 0, sizeof(mac));
		for (i = 0; i < n; i++)
			memcpy(mac[i].Addr, ea[i], ETHER_ADDR_LEN);
		status = uefi_call_wrapper(net->ReceiveFilters, 6, net,
		    mask | EFI_SIMPLE_NETWORK_RECEIVE_MULTICAST, 0, FALSE,
		    (UINTN)n, mac);
		if (!EFI_ERROR(status))
			return 0;
	}
	if ((can & EFI_SIMPLE_NETWORK_RECEIVE_PROMISCUOUS_MULTICAST) != 0) {
		status = uefi_call_wrapper(net->ReceiveFilters, 6, net,
		    mask | EFI_SIMPLE_NETWORK_RECEIVE_PROMISCUOUS_MULTICAST, 0,
		    FALSE, (UINTN)0, NULL);
		if (!EFI_ERROR(status))
			return 0;
	}
	if ((can & EFI_SIMPLE_NETWORK_RECEIVE_PROMISCUOUS) != 0) {
		status = uefi_call_wrapper(net->ReceiveFilters, 6, net,
		    mask | EFI_SIMPLE_NETWORK_RECEIVE_PROMISCUOUS, 0, FALSE,
		    (UINTN)0, NULL);
		if (!EFI_ERROR(status))
			return 0;
	}
	/*
	 * Drivers that filter nothing may say that they have no room for
	 * groups.  If this one does drop them, most answers still come to
	 * our own address, and nobody waits for the others for long.
	 */
	return 0;
}

/*
 * The firmware's DHCPv6 exchange: our address and the identity it was
 * given to, and the server this loader came from.
 */
static void
efi_net6_firmware(const EFI_PXE_BASE_CODE_MODE *mode)
{
	const EFI_PXE_BASE_CODE_DHCPV6_PACKET *pkt[3];
	struct nb6_dhcp dh;
	struct nb6_url url;
	u_int i;

	pkt[0] = mode->PxeReplyReceived ? &mode->PxeReply.Dhcpv6 : NULL;
	pkt[1] = mode->ProxyOfferReceived ? &mode->ProxyOffer.Dhcpv6 : NULL;
	pkt[2] = mode->DhcpAckReceived ? &mode->DhcpAck.Dhcpv6 : NULL;
	for (i = 0; i < __arraycount(pkt); i++) {
		if (pkt[i] == NULL)
			continue;
		/*
		 * How long a packet is, nobody says; zeros follow it,
		 * which may end in the middle of an option.  What was
		 * read before that is good.
		 */
		(void)nb6_dhcp_parse(pkt[i], sizeof(*pkt[i]), &dh);
		if (net6_file.nu_scheme != NB6_TFTP &&
		    nb6_dhcp_bootfile(&dh, &url) && url.nu_scheme == NB6_TFTP)
			net6_file = url;
		if (i == 2)
			nb6_info_dhcp(&net6_info, &dh);
	}

	/* The address is also given by itself. */
	if ((net6_info.nbi_flags & htonl(NB6_INFO_ADDR)) == 0) {
		memcpy(&net6_info.nbi_addr, &mode->StationIp, 16);
		if (nb6_unicast(&net6_info.nbi_addr)) {
			net6_info.nbi_vltime = net6_info.nbi_pltime = 0xffffffff;
			net6_info.nbi_flags |=
			    htonl(NB6_INFO_ADDR | NB6_INFO_DHCP);
		}
	}
}

/*
 * Did this loader come over IPv6?  Ask the very handle it was loaded
 * from: after a boot over one family failed, the firmware tries the
 * other, and the PXE protocol of the first may still tell of its
 * exchange.  The handle's path says it where it has a node for the
 * family; firmware with an early IPv6 stack may leave that out, and
 * then the PXE protocol's mode does.  No other protocol is relied on,
 * and what the mode does not tell, net6_config() asks the network for.
 *
 * To be called before an interface is opened exclusively, which ends the
 * firmware's use of it and takes the PXE protocol away.
 */
void
efi_net6_probe(EFI_HANDLE h, EFI_DEVICE_PATH *dp)
{
	EFI_PXE_BASE_CODE *pxe;
	EFI_STATUS status;
	bool pxe6 = false, path4 = false, path6 = false;

	nb6_info_init(&net6_info);

	for (; dp != NULL && !IsDevicePathEnd(dp);
	    dp = NextDevicePathNode(dp)) {
		if (DevicePathType(dp) != MESSAGING_DEVICE_PATH)
			continue;
		if (DevicePathSubType(dp) == MSG_IPv4_DP)
			path4 = true;
		else if (DevicePathSubType(dp) == MSG_IPv6_DP)
			path6 = true;
	}

	status = uefi_call_wrapper(BS->HandleProtocol, 3, h,
	    &PxeBaseCodeProtocol, (void **)&pxe);
	if (!EFI_ERROR(status) && pxe != NULL && pxe->Mode != NULL)
		pxe6 = pxe->Mode->UsingIpv6 &&
		    (path6 || pxe->Mode->Started ||
		     pxe->Mode->DhcpAckReceived || pxe->Mode->PxeReplyReceived);

	efi_net6_booted = path6 || (pxe6 && !path4);
	if (efi_net6_booted && pxe6)
		efi_net6_firmware(pxe->Mode);
}

/*
 * Find out how to go on.  A loader that came over IPv4 goes on with
 * IPv4 (inet, which returns 0 or an error), and IPv6 is not touched.
 * One that came over IPv6 does so if the network names a root there;
 * if not, IPv4 is asked for one; and if there is none either, the files
 * come from the server the loader came from.  In the last two cases the
 * question may have no answer, and inet is told not to wait for long.
 */
int
efi_net6_getparams(int sock, int (*inet)(int, bool))
{
	static enum { UNKNOWN, INET, INET6 } family = UNKNOWN;
	int error;

	if (family == UNKNOWN && !efi_net6_booted)
		family = INET;
	if (family == INET)
		return (*inet)(sock, true);
	if (family == INET6)
		return net6_activate(sock) == 0 ? 0 : EIO;

	(void)net6_config(sock);
	if ((net6_info.nbi_flags & htonl(NB6_INFO_ROOT)) != 0) {
		if (net6_activate(sock) == 0)
			goto inet6;
		net6_info.nbi_flags &= htonl(~(uint32_t)NB6_INFO_ROOT);
	}

	printf("net: no root over IPv6, trying IPv4\n");
	net_settimeout(6000);
	error = (*inet)(sock, false);
	net_settimeout(0);
	if (error == 0 && rootpath[0] != '\0') {
		family = INET;
		return 0;
	}
	if (net6_activate(sock) != 0) {
		if (error == 0)
			family = INET;
		return error;
	}
	/* Forget what IPv4 said: a server without files for us. */
	myip.s_addr = rootip.s_addr = INADDR_ANY;
	bootfile[0] = '\0';

inet6:
	family = INET6;
	net6_show();
	return 0;
}
