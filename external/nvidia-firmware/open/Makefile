#	The firmware of NVIDIA's own driver, nvidia(4): a submodule (dist;
#	NVIDIAFIRMWARESRCDIR elsewhere) with one directory per version.  The
#	driver takes only the firmware of its own version.
#
#	The files are installed as they are, not compressed like those of
#	linux-firmware: NVIDIA's licence allows passing them on unmodified.

NOMAN=		# defined

.include <bsd.own.mk>

# The driver's version.
_FWVERSION!=	awk '$$1 == "NV_VERSION=" { print $$2 }' \
		    ${NETBSDSRCDIR}/sys/modules/nvidia/srcs.mk
_FWDIR=		${NVIDIAFIRMWARESRCDIR}/${_FWVERSION}

.if !exists(${_FWDIR}/SHA256SUMS)
.error NVIDIAFIRMWARESRCDIR=${NVIDIAFIRMWARESRCDIR}: no firmware of version ${_FWVERSION} (git submodule update --init external/nvidia-firmware/open/dist)
.endif

FILESOWN=	${FIRMWAREOWN}
FILESGRP=	${FIRMWAREGRP}
FILESMODE=	${FIRMWAREMODE}
FILESDIR=	${FIRMWAREDIR}/nvidia/${_FWVERSION}

FILES=		${NVIDIAFIRMWARESRCDIR}/LICENSE
.for _f in gsp_ga10x.bin gsp_tu10x.bin ucodes_ga10x.bin ucodes_tu10x.bin
FILES+=		${_FWDIR}/${_f}
.endfor

.include <bsd.prog.mk>
