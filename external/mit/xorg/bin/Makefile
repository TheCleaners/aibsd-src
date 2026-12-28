#	$NetBSD: Makefile,v 1.20 2023/02/04 16:34:36 wiz Exp $

SUBDIR=	appres bdftopcf bdftruncate beforelight bitmap ccmakedep \
	cleanlinks cvt cxpm editres \
	fc-cache fc-cat fc-conflist fc-list fc-match fc-pattern \
	fc-query fc-scan fc-validate \
	fonttosfnt fslsfonts fstobdf glxgears glxinfo \
	iceauth ico imake listres lndir luit makedepend \
	makeg makestrs mergelib mkdirhier mkfontdir \
	mkfontscale mkhtmlindex oclock proxymngr revpath \
	rgb setxkbmap showfont smproxy sxpm \
	transset twm ucs2any viewres x11perf xauth xbiff xcalc \
	xclipboard xclock xcmsdb xconsole xcutsel xditview xdm \
	xdpyinfo xedit xev xeyes xf86dga xfd xfindproxy xfontsel \
	xfs xfsinfo xgamma xgc xhost xinit xinput xkbcomp \
	xkbevd xkbprint xkbutils xkill xload xlogo xlsatoms xlsclients \
	xlsfonts xmag xman xmessage xmh xmkmf xmlwf xmodmap xmore \
	xprop xrandr xrdb xrefresh xset xsetmode xsetpointer \
	xsetroot xsm xstdcmap xterm xvidtune \
	xvinfo xwd xwininfo xwud xdriinfo sessreg xcompmgr

SUBDIR+=ssh-askpass
SUBDIR+=xsetwallpaper

# vainfo and vulkaninfo, where libva and Vulkan are built
# (lib/mesa-which.mk).
.include <bsd.own.mk>
.include "../lib/mesa-which.mk"
.if !empty(LIBVA_GEN)
SUBDIR+=libva-utils/${LIBVA_GEN:T}
.endif
.if !empty(VULKAN_GEN)
SUBDIR+=vulkan-tools
.endif

.if ${MACHINE_ARCH} == "x86_64"
SUBDIR+=../../amdsmi/bin/amd-smi
.endif

.if ${MKROCM} != "no"
SUBDIR+=hipcc rocminfo
.endif

.include <bsd.subdir.mk>
