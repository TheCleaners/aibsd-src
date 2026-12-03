#	One driver's firmware (DRIVER, LICENCE): the files its FIRMWARE list
#	names, from the firmware repository FIRMWARESRCDIR, installed
#	xz-compressed (firmload(9) decompresses) in ${FIRMWAREDIR}/${DRIVER},
#	where firmload looks for them; FIRMWARE's links as symbolic links.

NOMAN=		# defined

.include <bsd.own.mk>

.if !exists(${FIRMWARESRCDIR}/WHENCE)
.error FIRMWARESRCDIR=${FIRMWARESRCDIR}: no linux-firmware (git submodule update --init external/linux-firmware/dist)
.endif

FILESOWN=	${FIRMWAREOWN}
FILESGRP=	${FIRMWAREGRP}
FILESMODE=	${FIRMWAREMODE}
FILESDIR=	${FIRMWAREDIR}/${DRIVER}

# The best ratio; decoding memory does not grow with the dictionary
# (firmload decodes into the image's own buffer).  One thread: the
# output is the same on every build host.
FIRMWARE_XZ=	${TOOL_XZ} -9e -T1 --check=crc32 -c

_FWFILES!=	awk 'NF == 1 { print $$1 }' ${.CURDIR}/FIRMWARE
_FWLINKS!=	awk 'NF == 3 { print $$1, $$3 }' ${.CURDIR}/FIRMWARE

.for _f in ${_FWFILES}
_i:=		${_f:S,^${DRIVER}/,,}
_o:=		${_i:S,/,_,g}.xz
FILES:=		${FILES} ${_o}
CLEANFILES:=	${CLEANFILES} ${_o}
FILESBUILD_${_o}:=yes
FILESNAME_${_o}:=${_i:T}.xz
.if ${_i:H} != ${_i} && ${_i:H} != "."
FILESDIR_${_o}:=${FIRMWAREDIR}/${DRIVER}/${_i:H}
.endif
${_o}: ${FIRMWARESRCDIR}/${_f}
	${_MKTARGET_CREATE}
	${FIRMWARE_XZ} ${.ALLSRC} > ${.TARGET}.tmp && mv ${.TARGET}.tmp ${.TARGET}
.endfor

.for _l _r in ${_FWLINKS}
SYMLINKS+=	${_r}.xz ${FIRMWAREDIR}/${DRIVER}/${_l:S,^${DRIVER}/,,}.xz
.endfor

FILES+=		${FIRMWARESRCDIR}/LICENSES/${LICENCE}

.include <bsd.prog.mk>
