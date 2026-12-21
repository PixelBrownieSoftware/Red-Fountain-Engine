# Cross-compile a Windows x64 PE with Clang + lld, using Wine's Win32 headers
# and import libraries (no MinGW sysroot required). Set CLANG to the clang
# executable and optionally WINE_DEV_DIR to the Wine development prefix.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER_TARGET x86_64-windows-gnu)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

if(DEFINED ENV{CLANG} AND NOT "$ENV{CLANG}" STREQUAL "")
    set(CMAKE_C_COMPILER "$ENV{CLANG}")
else()
    find_program(CMAKE_C_COMPILER NAMES clang)
endif()
if(NOT CMAKE_C_COMPILER)
    message(FATAL_ERROR "windows-wine toolchain needs CLANG=/path/to/clang")
endif()

if(DEFINED ENV{WINE_DEV_DIR} AND NOT "$ENV{WINE_DEV_DIR}" STREQUAL "")
    set(WINE_DEV_DIR "$ENV{WINE_DEV_DIR}")
elseif(EXISTS "/opt/wine-devel/include/wine/windows/windows.h")
    set(WINE_DEV_DIR "/opt/wine-devel")
elseif(EXISTS "/usr/include/wine/windows/windows.h")
    set(WINE_DEV_DIR "/usr")
else()
    message(FATAL_ERROR "windows-wine toolchain could not find Wine Windows headers; set WINE_DEV_DIR")
endif()

if(EXISTS "${WINE_DEV_DIR}/lib/wine/x86_64-windows/libucrtbase.a")
    set(WINE_LIB_DIR "${WINE_DEV_DIR}/lib/wine/x86_64-windows")
elseif(EXISTS "/usr/lib/x86_64-linux-gnu/wine/x86_64-windows/libucrtbase.a")
    set(WINE_LIB_DIR "/usr/lib/x86_64-linux-gnu/wine/x86_64-windows")
else()
    message(FATAL_ERROR "windows-wine toolchain could not find Wine x86_64-windows import libraries")
endif()

get_filename_component(CLANG_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
find_program(LLD_EXECUTABLE NAMES lld ld.lld PATHS "${CLANG_DIR}" NO_DEFAULT_PATH)
if(NOT LLD_EXECUTABLE)
    find_program(LLD_EXECUTABLE NAMES lld ld.lld)
endif()
if(NOT LLD_EXECUTABLE)
    message(FATAL_ERROR "windows-wine toolchain could not find lld next to clang")
endif()

# clang's -fuse-ld= flag does not accept spaces in paths; place a symlink in
# a space-free temporary toolchain directory.
if(DEFINED ENV{REDEN_TOOLCHAIN_BIN} AND NOT "$ENV{REDEN_TOOLCHAIN_BIN}" STREQUAL "")
    set(TOOLCHAIN_LINK_BIN "$ENV{REDEN_TOOLCHAIN_BIN}")
else()
    set(TOOLCHAIN_LINK_BIN "/tmp/reden-win32-toolchain")
endif()
file(MAKE_DIRECTORY "${TOOLCHAIN_LINK_BIN}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E create_symlink
    "${LLD_EXECUTABLE}" "${TOOLCHAIN_LINK_BIN}/ld.lld")
set(CMAKE_LINKER "${TOOLCHAIN_LINK_BIN}/ld.lld")

execute_process(COMMAND "${CMAKE_C_COMPILER}" -print-resource-dir
    OUTPUT_VARIABLE CLANG_RESOURCE_DIR OUTPUT_STRIP_TRAILING_WHITESPACE)
set(CMAKE_C_FLAGS_INIT "-nostdinc -isystem ${CLANG_RESOURCE_DIR}/include -isystem ${WINE_DEV_DIR}/include/wine/msvcrt -isystem ${WINE_DEV_DIR}/include/wine/windows -isystem ${WINE_DEV_DIR}/include/wine -fno-stack-protector -mno-stack-arg-probe")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=${TOOLCHAIN_LINK_BIN}/ld.lld -L${WINE_LIB_DIR}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
