# Cross-compile RedFountainEngine headless Linux for RISC-V 64 and run
# tests through QEMU user-mode emulation.
#
# Requires:
#   sudo apt-get install gcc-riscv64-linux-gnu qemu-user
#
# Optional environment overrides:
#   RISCV64_CC              riscv64-linux-gnu-gcc executable
#   RISCV64_QEMU            qemu-riscv64 executable
#   RISCV64_SYSROOT         QEMU -L sysroot (default /usr/riscv64-linux-gnu)
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR riscv64)

if(DEFINED ENV{RISCV64_CC} AND NOT "$ENV{RISCV64_CC}" STREQUAL "")
    set(CMAKE_C_COMPILER "$ENV{RISCV64_CC}")
else()
    find_program(REDEN_RISCV64_CC NAMES riscv64-linux-gnu-gcc)
    if(NOT REDEN_RISCV64_CC)
        message(FATAL_ERROR
            "linux-riscv64 toolchain could not find riscv64-linux-gnu-gcc; "
            "install gcc-riscv64-linux-gnu or set RISCV64_CC")
    endif()
    set(CMAKE_C_COMPILER "${REDEN_RISCV64_CC}")
endif()

if(DEFINED ENV{RISCV64_QEMU} AND NOT "$ENV{RISCV64_QEMU}" STREQUAL "")
    set(REDEN_RISCV64_QEMU "$ENV{RISCV64_QEMU}")
else()
    find_program(REDEN_RISCV64_QEMU NAMES qemu-riscv64 qemu-riscv64-static)
    if(NOT REDEN_RISCV64_QEMU)
        message(FATAL_ERROR
            "linux-riscv64 toolchain could not find qemu-riscv64; "
            "install qemu-user or set RISCV64_QEMU")
    endif()
endif()

if(DEFINED ENV{RISCV64_SYSROOT} AND NOT "$ENV{RISCV64_SYSROOT}" STREQUAL "")
    set(REDEN_RISCV64_SYSROOT "$ENV{RISCV64_SYSROOT}")
else()
    set(REDEN_RISCV64_SYSROOT "/usr/riscv64-linux-gnu")
endif()

set(CMAKE_CROSSCOMPILING_EMULATOR
    "${REDEN_RISCV64_QEMU};-L;${REDEN_RISCV64_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH "${REDEN_RISCV64_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
