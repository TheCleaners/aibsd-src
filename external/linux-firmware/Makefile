#	The firmware of the DRM drivers, from linux-firmware: see firmware.sh.

.include <bsd.own.mk>

.if !exists(${FIRMWARESRCDIR}/WHENCE) && !make(obj) && !make(clean) && !make(cleandir)
.warning No GPU firmware: FIRMWARESRCDIR=${FIRMWARESRCDIR} has no linux-firmware (git submodule update --init external/linux-firmware/dist)
.endif

.if ${MKAMDGPUFIRMWARE} != "no"
SUBDIR+=	amdgpu
.endif
.if ${MKI915FIRMWARE} != "no"
SUBDIR+=	i915
.endif
.if ${MKRADEONFIRMWARE} != "no"
SUBDIR+=	radeon
.endif
.if ${MKNOUVEAUFIRMWARE} != "no"
SUBDIR+=	nouveau
.endif

.include <bsd.subdir.mk>
