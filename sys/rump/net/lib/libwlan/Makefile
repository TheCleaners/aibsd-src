#	$NetBSD$
#
# The 802.11 stack (FreeBSD's net80211, sys/net80211) as a rump kernel
# component, with every option on.  The legacy stack is libnet80211.

S!=	cd ${.CURDIR}/../../../..; pwd

.PATH:	${S}/net80211 ${S}/net80211/dist/net80211 ${S}/net80211/compat

LIB=	rumpnet_wlan
COMMENT=IEEE 802.11 stack (FreeBSD net80211)

SRCS=	ieee80211.c ieee80211_acl.c ieee80211_action.c ieee80211_adhoc.c \
	ieee80211_ageq.c ieee80211_amrr.c ieee80211_compat.c \
	ieee80211_crypto.c ieee80211_crypto_ccmp.c ieee80211_crypto_gcm.c \
	ieee80211_crypto_gcmp.c ieee80211_crypto_none.c \
	ieee80211_crypto_tkip.c ieee80211_crypto_wep.c ieee80211_dfs.c \
	ieee80211_hostap.c ieee80211_ht.c ieee80211_hwmp.c \
	ieee80211_input.c ieee80211_ioctl.c ieee80211_mesh.c \
	ieee80211_monitor.c ieee80211_netbsd.c ieee80211_node.c \
	ieee80211_output.c ieee80211_phy.c ieee80211_power.c \
	ieee80211_proto.c ieee80211_radiotap.c ieee80211_ratectl.c \
	ieee80211_ratectl_none.c ieee80211_regdomain.c \
	ieee80211_rssadapt.c ieee80211_scan.c ieee80211_scan_sta.c \
	ieee80211_scan_sw.c ieee80211_sta.c ieee80211_superg.c \
	ieee80211_tdma.c ieee80211_vht.c ieee80211_wds.c ieee80211_xauth.c
SRCS+=	wlan_component.c

# As files.net80211 builds the stack's files: the FreeBSD kernel
# interfaces in front, kernel options from opt/.
CPPFLAGS+=	-I${.CURDIR}/opt -I${S}/net80211/compat
CPPFLAGS+=	-include ${S}/net80211/compat/ieee80211_compat.h
# (COPTS: Makefile.inc sets CWARNFLAGS; the kernel's warning set has
# -Wno-type-limits too.)
# FreeBSD builds its kernel with -fwrapv; the code relies on it.
COPTS+=	-fwrapv
COPTS+=	-Wno-shadow -Wno-pointer-arith -Wno-write-strings -Wno-type-limits
COPTS.ieee80211_phy.c+=		-Wno-return-type
COPTS.ieee80211_mesh.c+=	${CC_WNO_OLD_STYLE_DECLARATION} -Wno-unused-function
COPTS.ieee80211_crypto.c+=	-Wno-unused-function
COPTS.ieee80211_crypto_ccmp.c+=	${CC_WNO_MAYBE_UNINITIALIZED}
COPTS.ieee80211_crypto_gcmp.c+=	${CC_WNO_MAYBE_UNINITIALIZED}
COPTS.ieee80211_superg.c+=	${CC_WNO_MAYBE_UNINITIALIZED}

.include <bsd.lib.mk>
.include <bsd.klinks.mk>
