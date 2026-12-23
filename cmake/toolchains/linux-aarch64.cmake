# Cross-compile RedFountainEngine headless Linux for AArch64 and run tests
# through QEMU user-mode emulation.
#
# Requires:
#   sudo apt-get install gcc-aarch64-linux-gnu qemu-user
#
# Optional environment overrides:
#   AARCH64_CC              aarch64-linux-gnu-gcc executable
#   AARCH64_QEMU            qemu-aarch64 executable
#   AARCH64_SYSROOT         QEMU -L sysroot (default /usr/aarch64-linux-gnu)
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

if(DEFINED ENV{AARCH64_CC} AND NOT "$ENV{AARCH64_CC}" STREQUAL "")
    set(CMAKE_C_COMPILER "$ENV{AARCH64_CC}")
else()
    find_program(REDEN_AARCH64_CC NAMES aarch64-linux-gnu-gcc)
    if(NOT REDEN_AARCH64_CC)
        message(FATAL_ERROR
            "linux-aarch64 toolchain could not find aarch64-linux-gnu-gcc; "
            "install gcc-aarch64-linux-gnu or set AARCH64_CC")
    endif()
    set(CMAKE_C_COMPILER "${REDEN_AARCH64_CC}")
endif()

if(DEFINED ENV{AARCH64_QEMU} AND NOT "$ENV{AARCH64_QEMU}" STREQUAL "")
    set(REDEN_AARCH64_QEMU "$ENV{AARCH64_QEMU}")
else()
    find_program(REDEN_AARCH64_QEMU NAMES qemu-aarch64 qemu-aarch64-static)
    if(NOT REDEN_AARCH64_QEMU)
        message(FATAL_ERROR
            "linux-aarch64 toolchain could not find qemu-aarch64; "
            "install qemu-user or set AARCH64_QEMU")
    endif()
endif()

if(DEFINED ENV{AARCH64_SYSROOT} AND NOT "$ENV{AARCH64_SYSROOT}" STREQUAL "")
    set(REDEN_AARCH64_SYSROOT "$ENV{AARCH64_SYSROOT}")
else()
    set(REDEN_AARCH64_SYSROOT "/usr/aarch64-linux-gnu")
endif()

set(CMAKE_CROSSCOMPILING_EMULATOR
    "${REDEN_AARCH64_QEMU};-L;${REDEN_AARCH64_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH "${REDEN_AARCH64_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
