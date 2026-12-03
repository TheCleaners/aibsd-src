#	The firmware of the DRM drivers, from linux-firmware: see firmware.sh.

.include <bsd.own.mk>

.if ${MKAMDGPUFIRMWARE} != "no"
SUBDIR+=	amdgpu
.endif
.if ${MKRADEONFIRMWARE} != "no"
SUBDIR+=	radeon
.endif
.if ${MKNOUVEAUFIRMWARE} != "no"
SUBDIR+=	nouveau
.endif

.include <bsd.subdir.mk>
