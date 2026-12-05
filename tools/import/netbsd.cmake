# A NetBSD target for CMake, from the environment, so that no path of
# the configuring machine is in the configuration:
#   NETBSD_TOOLDIR   build.sh's TOOLDIR (the cross clang, binutils)
#   NETBSD_SYSROOT   the DESTDIR to build against
#   NETBSD_TRIPLE    ${MACHINE_GNU_PLATFORM}, e.g. x86_64--netbsd
#   NETBSD_ARCH      ${MACHINE_ARCH}, e.g. x86_64
set(CMAKE_SYSTEM_NAME NetBSD)
set(CMAKE_SYSTEM_VERSION 11.99)
set(CMAKE_SYSTEM_PROCESSOR $ENV{NETBSD_ARCH})
set(CMAKE_SYSROOT $ENV{NETBSD_SYSROOT})
set(_t $ENV{NETBSD_TOOLDIR}/bin/$ENV{NETBSD_TRIPLE})
set(CMAKE_C_COMPILER ${_t}-clang)
set(CMAKE_CXX_COMPILER ${_t}-clang++)
set(CMAKE_ASM_COMPILER ${_t}-clang)
set(CMAKE_AR ${_t}-ar)
set(CMAKE_RANLIB ${_t}-ranlib)
set(CMAKE_NM ${_t}-nm)
set(CMAKE_OBJCOPY ${_t}-objcopy)
set(CMAKE_STRIP ${_t}-strip)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
