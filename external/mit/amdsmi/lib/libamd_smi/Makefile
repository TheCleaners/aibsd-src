#	$NetBSD$

# AMD's system management library: reads the state of AMD GPUs from
# sysfs and through libdrm_amdgpu, which it opens when it starts.
# Without its part for server CPUs (ENABLE_ESMI_LIB), which needs a
# driver that there is not.

LIBISCXX=	yes
NOLINT=		yes

.include <bsd.own.mk>

AMDSMI=		${.CURDIR}/../..
DIST=		${AMDSMI}/dist
.PATH:		${DIST}/src/amd_smi ${DIST}/src/ras-decode
.PATH:		${DIST}/rocm_smi/src ${DIST}/third_party/shared_mutex

LIB=		amd_smi

SRCS=		amd_smi.cc amd_smi_common.cc amd_smi_cper.cc amd_smi_drm.cc \
		amd_smi_gpu_device.cc amd_smi_socket.cc \
		amd_smi_system.cc amd_smi_utils.cc amd_smi_uuid.cc fdinfo.cc \
		scoped_fd.cc
SRCS+=		rocm_smi.cc rocm_smi_binary_parser.cc rocm_smi_board_temp.cc \
		rocm_smi_counters.cc rocm_smi_device.cc \
		rocm_smi_dyn_gpu_metrics.cc rocm_smi_gpu_metrics.cc \
		rocm_smi_io_link.cc rocm_smi_kfd.cc rocm_smi_logger.cc \
		rocm_smi_main.cc rocm_smi_monitor.cc rocm_smi_npm.cc \
		rocm_smi_power_mon.cc rocm_smi_utils.cc
SRCS+=		shared_mutex.cc
# Ours; see there.
SRCS+=		apu_metrics.cc lib_loader.cc
SRCS+=		aca_decode.c aca_fields.c aca_tables.c aca_version.c \
		boot_decode.c error_map.c json_printer.c json_util.c \
		ras_decode_api.c

CPPFLAGS+=	-I${AMDSMI}/include -I${DIST}/include
CPPFLAGS+=	-I${DIST}/include/amd_smi -I${DIST}/include/ras-decode
CPPFLAGS+=	-I${DIST}/rocm_smi/include -I${DIST}/third_party/shared_mutex
CPPFLAGS+=	-I${DESTDIR}${X11INCDIR} -I${DESTDIR}${X11INCDIR}/libdrm
CPPFLAGS+=	-DNDEBUG
CPPFLAGS.amd_smi.cc+=	\
	-Drsmi_dev_gpu_metrics_info_get=amdsmi_gpu_metrics_info_get
# For PATH_MAX.
CPPFLAGS.amd_smi.cc+=	-include limits.h
CPPFLAGS.fdinfo.cc+=	-include limits.h

# Upstream's.
CXXFLAGS+=	-fno-rtti

# String constants handed to char *.
COPTS.rocm_smi.cc+=	-Wno-error=write-strings

INCSDIR=	${X11INCDIR}/amd_smi
INCS=		amdsmi.h
.PATH:		${DIST}/include/amd_smi

LDADD+=		-lpthread -lrt
DPADD+=		${LIBPTHREAD} ${LIBRT}

.include <bsd.x11.mk>
.include <bsd.lib.mk>
