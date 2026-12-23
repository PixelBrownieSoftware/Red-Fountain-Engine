cmake_minimum_required(VERSION 3.21)
project(RedFountainEngine C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
    add_compile_options(/W3)
else()
    add_compile_options(-Wall -Wextra -pedantic)
endif()

option(REDEN_WITH_SDL "Deprecated alias: build with the SDL3 platform backend" ON)
set(REDEN_PLATFORM_BACKEND "SDL" CACHE STRING "Compile-time platform/windowing backend (SDL, X11 or HEADLESS)")
set_property(CACHE REDEN_PLATFORM_BACKEND PROPERTY STRINGS SDL X11 HEADLESS)
option(REDEN_BUILD_REDSTONE "Build the native Red Stone Forge CLI compiler (Linux x86-64)" OFF)
set(REDEN_HOST_REDSTONE "" CACHE FILEPATH "Optional host-built redstone binary for cross-target host bundle tests")
set(REDEN_WEB_WORLD "" CACHE PATH "External world folder (containing manifest.real) to bundle into a WASM build")
set(REDEN_PLATFORM_HOST_VERSION "0.1.0" CACHE STRING "Grey-box platform host artifact version")
set(REDEN_PLATFORM_HOST_ABI 1)
set(REDEN_PLATFORM_HOST_CAPABILITIES 63)
if(EMSCRIPTEN)
    set(REDEN_TARGET_TRIPLE "wasm32-browser")
elseif(WIN32)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64|arm64")
        set(REDEN_TARGET_TRIPLE "aarch64-windows-win64")
    else()
        set(REDEN_TARGET_TRIPLE "x86_64-windows-win64")
    endif()
elseif(APPLE)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64|arm64")
        set(REDEN_TARGET_TRIPLE "aarch64-macos-darwin")
    else()
        set(REDEN_TARGET_TRIPLE "x86_64-macos-darwin")
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
        set(REDEN_TARGET_TRIPLE "aarch64-linux-aapcs64")
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "riscv64")
        set(REDEN_TARGET_TRIPLE "riscv64-linux-lp64d")
    else()
        set(REDEN_TARGET_TRIPLE "x86_64-linux-sysv")
    endif()
else()
    set(REDEN_TARGET_TRIPLE "unknown-target")
endif()

if(NOT REDEN_WITH_SDL AND REDEN_PLATFORM_BACKEND STREQUAL "SDL")
    set(REDEN_PLATFORM_BACKEND "HEADLESS")
endif()
string(TOUPPER "${REDEN_PLATFORM_BACKEND}" REDEN_PLATFORM_BACKEND_UPPER)
if(REDEN_PLATFORM_BACKEND_UPPER STREQUAL "SDL")
    set(REDEN_PLATFORM_BACKEND "SDL")
    set(REDEN_WITH_SDL ON)
elseif(REDEN_PLATFORM_BACKEND_UPPER STREQUAL "X11")
    if(NOT UNIX OR APPLE OR EMSCRIPTEN OR WIN32)
        message(FATAL_ERROR "REDEN_PLATFORM_BACKEND=X11 is supported on Unix/X11 systems only")
    endif()
    set(REDEN_PLATFORM_BACKEND "X11")
    set(REDEN_WITH_SDL OFF)
elseif(REDEN_PLATFORM_BACKEND_UPPER STREQUAL "WIN32")
    if(NOT WIN32)
        message(FATAL_ERROR "REDEN_PLATFORM_BACKEND=WIN32 requires a Windows target/toolchain")
    endif()
    set(REDEN_PLATFORM_BACKEND "WIN32")
    set(REDEN_WITH_SDL OFF)
elseif(REDEN_PLATFORM_BACKEND_UPPER STREQUAL "HEADLESS" OR REDEN_PLATFORM_BACKEND_UPPER STREQUAL "NULL")
    set(REDEN_PLATFORM_BACKEND "HEADLESS")
    set(REDEN_WITH_SDL OFF)
else()
    message(FATAL_ERROR "Unknown REDEN_PLATFORM_BACKEND '${REDEN_PLATFORM_BACKEND}' (use SDL, X11, WIN32 or HEADLESS)")
endif()
message(STATUS "RedFountainEngine platform backend: ${REDEN_PLATFORM_BACKEND}")

if(REDEN_WITH_SDL)
    include(FetchContent)
    find_package(SDL3 3.2 QUIET CONFIG)
    if(NOT SDL3_FOUND AND NOT TARGET SDL3::SDL3)
        message(STATUS "SDL3 not found; fetching pinned SDL3 release")
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TESTS OFF CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG release-3.2.20
            GIT_SHALLOW TRUE
            GIT_PROGRESS TRUE)
        FetchContent_MakeAvailable(SDL3)
    endif()
    find_package(SDL3_ttf 3.2 QUIET CONFIG)
    if(NOT SDL3_ttf_FOUND AND NOT TARGET SDL3_ttf::SDL3_ttf)
        message(STATUS "SDL3_ttf not found; fetching pinned SDL3_ttf release")
        set(SDLTTF_VENDORED ON CACHE BOOL "" FORCE)
        set(SDLTTF_HARFBUZZ OFF CACHE BOOL "" FORCE)
        set(SDLTTF_PLUTOSVG OFF CACHE BOOL "" FORCE)
        set(SDLTTF_SAMPLES OFF CACHE BOOL "" FORCE)
        set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3_ttf
            GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
            GIT_TAG release-3.2.2
            GIT_SHALLOW TRUE
            GIT_PROGRESS TRUE)
        FetchContent_MakeAvailable(SDL3_ttf)
    endif()
endif()

# Legacy opt-in C interpreter sources live under archive/c-interpreter/.
set(REDEN_C_ARCHIVE_DIR "${CMAKE_SOURCE_DIR}/archive/c-interpreter")

# Anima (C host/platform layer)
file(GLOB ANIMA_SOURCES CONFIGURE_DEPENDS "anima/src/*.c")
file(GLOB REDEN_LEGACY_ANIMA_SOURCES CONFIGURE_DEPENDS
     "${REDEN_C_ARCHIVE_DIR}/anima/src/*.c")
list(FILTER ANIMA_SOURCES EXCLUDE REGEX "main\\.c$")
list(FILTER ANIMA_SOURCES EXCLUDE REGEX "platform_(sdl|headless|x11|win32)\\.c$")
list(FILTER ANIMA_SOURCES EXCLUDE REGEX "win32_entry\\.c$")
if(REDEN_PLATFORM_BACKEND STREQUAL "SDL")
    list(APPEND ANIMA_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/platform_sdl.c")
elseif(REDEN_PLATFORM_BACKEND STREQUAL "X11")
    list(APPEND ANIMA_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/platform_x11.c")
elseif(REDEN_PLATFORM_BACKEND STREQUAL "WIN32")
    list(APPEND ANIMA_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/platform_win32.c")
    list(APPEND ANIMA_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/win32_entry.c")
else()
    list(APPEND ANIMA_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/platform_headless.c")
endif()
add_library(anima STATIC ${ANIMA_SOURCES} ${REDEN_LEGACY_ANIMA_SOURCES}
            third_party/monocypher/monocypher.c)
target_compile_definitions(anima PRIVATE REDEN_ENABLE_LEGACY_INTERPRETER=1)
# The CPU software rasterizer and its X11 presenter are pixel-loop heavy; at
# -O0 (Debug presets) they make every frame take hundreds of milliseconds.
# Keep debug info but optimize just those hot backend files.
if(NOT MSVC AND NOT EMSCRIPTEN AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(
        "${CMAKE_SOURCE_DIR}/anima/src/render_driver.c"
        "${CMAKE_SOURCE_DIR}/anima/src/platform_x11.c"
        PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Debug>:-O2>")
endif()
target_include_directories(anima PUBLIC
    anima/include
    "${REDEN_C_ARCHIVE_DIR}/anima/include"
    "${REDEN_C_ARCHIVE_DIR}/arbiter/include"
    PRIVATE third_party/monocypher)
if(NOT MSVC AND NOT (REDEN_PLATFORM_BACKEND STREQUAL "WIN32"))
    target_link_libraries(anima PUBLIC m)
endif()
if(WIN32 AND NOT MINGW)
    target_link_libraries(anima PUBLIC ws2_32)
endif()
if(REDEN_WITH_SDL AND TARGET SDL3::SDL3)
    target_compile_definitions(anima PUBLIC REDEN_BACKEND_SDL=1 REDEN_HAVE_SDL3=1)
    target_link_libraries(anima PUBLIC SDL3::SDL3)
    if(TARGET SDL3_ttf::SDL3_ttf)
        target_compile_definitions(anima PUBLIC REDEN_HAVE_TTF)
        target_link_libraries(anima PUBLIC SDL3_ttf::SDL3_ttf)
    endif()
elseif(REDEN_PLATFORM_BACKEND STREQUAL "X11")
    target_compile_definitions(anima PUBLIC REDEN_BACKEND_X11=1)
    if(NOT MSVC)
        target_link_libraries(anima PUBLIC ${CMAKE_DL_LIBS})
    endif()
elseif(REDEN_PLATFORM_BACKEND STREQUAL "WIN32")
    target_compile_definitions(anima PUBLIC REDEN_BACKEND_WIN32=1)
    target_link_libraries(anima PUBLIC user32 gdi32 advapi32 bcrypt kernel32)
else()
    target_compile_definitions(anima PUBLIC REDEN_BACKEND_HEADLESS=1)
endif()

# Arbiter (legacy C interpreter and runtime oracle)
file(GLOB ARBITER_SOURCES CONFIGURE_DEPENDS
     "${REDEN_C_ARCHIVE_DIR}/arbiter/src/*.c")
add_library(arbiter STATIC ${ARBITER_SOURCES})
target_include_directories(arbiter PUBLIC
    "${REDEN_C_ARCHIVE_DIR}/arbiter/include")
if(REDEN_PLATFORM_BACKEND STREQUAL "WIN32")
    # Windows imports come from the platform/Wine import libraries; no m/dl.
elseif(MSVC)
    target_link_libraries(arbiter PUBLIC ${CMAKE_DL_LIBS})
else()
    target_link_libraries(arbiter PUBLIC m ${CMAKE_DL_LIBS})
endif()

# Game executable. REAL content and worlds are loaded from files at runtime.
add_executable(game anima/src/main.c)
target_link_libraries(game PRIVATE anima arbiter)
target_include_directories(game PRIVATE
    anima/include
    "${REDEN_C_ARCHIVE_DIR}/anima/include"
    "${REDEN_C_ARCHIVE_DIR}/arbiter/include")
if(REDEN_PLATFORM_BACKEND STREQUAL "WIN32")
    target_link_libraries(game PRIVATE shell32 ucrtbase msvcrt kernel32)
    target_link_options(game PRIVATE "-nostdlib" "-Wl,--entry=reden_entry" "-Wl,--stack,16777216")
endif()

if(EMSCRIPTEN)
    if(NOT TARGET SDL3::SDL3 OR NOT TARGET SDL3_ttf::SDL3_ttf)
        message(FATAL_ERROR "The browser build requires SDL3 and SDL3_ttf 3.2+ for Emscripten.")
    endif()
    set_target_properties(game PROPERTIES SUFFIX ".html" OUTPUT_NAME "index")
    configure_file(fonts/DejaVu-LICENSE.txt DejaVu-LICENSE.txt COPYONLY)
    set(REDEN_WEB_PATHS
        red_fountain_pull.real
        redenfountaininteractivelogo.png
        fonts/DejaVuSans.ttf
        arbiter/real
        examples/launcher.real
        examples/config/engine.real
        examples/config/keybindings.real
        examples/config/projects.real
        examples/game
        examples/lib
        examples/assets
        character-editor
        interactive-fiction/core.real)
    foreach(path IN LISTS REDEN_WEB_PATHS)
        target_link_options(game PRIVATE
            "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/${path}@/${path}\"")
    endforeach()
    target_link_options(game PRIVATE
        "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/wasm/display.real@/examples/config/display.real\"")
    if(REDEN_WEB_WORLD)
        if(NOT EXISTS "${REDEN_WEB_WORLD}/manifest.real")
            message(FATAL_ERROR "REDEN_WEB_WORLD must contain manifest.real: ${REDEN_WEB_WORLD}")
        endif()
        target_link_options(game PRIVATE
            "SHELL:--preload-file \"${REDEN_WEB_WORLD}@/world\"")
        target_compile_definitions(game PRIVATE "REDEN_WEB_DEFAULT_PROJECT=\"/world\"")
    endif()
    target_link_options(game PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sSTACK_SIZE=8388608"
        "SHELL:--shell-file \"${CMAKE_SOURCE_DIR}/wasm/shell.html\"")
    return()
endif()

# Grey-box platform host artifact: platform/render/input/file-watch services
# only.  It never links the C interpreter bootstrap/archive seed; the shipped
# REAL runtime is a separate payload wrapped by redstone packaging.
if(NOT EMSCRIPTEN)
    set(REDEN_PLATFORM_HOST_SOURCES
        anima/src/platform_host_main.c
        anima/src/native_runtime_host.c
        anima/src/platform_driver.c
        anima/src/input_manager.c
        anima/src/io_system.c
        anima/src/render_driver.c
        anima/src/renderer_2d.c
        anima/src/bitmap_font.c
        anima/src/ui_font.c
        anima/src/image_info.c
        anima/src/stb_image_impl.c
        anima/src/vessel.c
        third_party/monocypher/monocypher.c)
    if(REDEN_PLATFORM_BACKEND STREQUAL "SDL")
        list(APPEND REDEN_PLATFORM_HOST_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/platform_sdl.c")
    elseif(REDEN_PLATFORM_BACKEND STREQUAL "X11")
        list(APPEND REDEN_PLATFORM_HOST_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/platform_x11.c")
    elseif(REDEN_PLATFORM_BACKEND STREQUAL "WIN32")
        list(APPEND REDEN_PLATFORM_HOST_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/platform_win32.c")
        list(APPEND REDEN_PLATFORM_HOST_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/win32_entry.c")
    else()
        list(APPEND REDEN_PLATFORM_HOST_SOURCES "${CMAKE_SOURCE_DIR}/anima/src/platform_headless.c")
    endif()
    add_executable(platform_host ${REDEN_PLATFORM_HOST_SOURCES})
    set_target_properties(platform_host PROPERTIES
        OUTPUT_NAME "platform-host"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    target_include_directories(platform_host PRIVATE
        anima/include
        "${REDEN_C_ARCHIVE_DIR}/anima/include"
        "${REDEN_C_ARCHIVE_DIR}/arbiter/include"
        third_party/monocypher)
    target_compile_definitions(platform_host PRIVATE
        "REDEN_PLATFORM_HOST_VERSION=\"${REDEN_PLATFORM_HOST_VERSION}\""
        "REDEN_PLATFORM_HOST_TARGET=\"${REDEN_TARGET_TRIPLE}\""
        "REDEN_PLATFORM_HOST_BACKEND=\"${REDEN_PLATFORM_BACKEND}\""
        "REDEN_PLATFORM_HOST_ABI=${REDEN_PLATFORM_HOST_ABI}"
        "REDEN_PLATFORM_HOST_CAPABILITIES=${REDEN_PLATFORM_HOST_CAPABILITIES}")
    if(NOT MSVC AND NOT (REDEN_PLATFORM_BACKEND STREQUAL "WIN32"))
        target_link_libraries(platform_host PRIVATE m)
    endif()
    if(REDEN_WITH_SDL AND TARGET SDL3::SDL3)
        target_compile_definitions(platform_host PRIVATE REDEN_BACKEND_SDL=1 REDEN_HAVE_SDL3=1)
        target_link_libraries(platform_host PRIVATE SDL3::SDL3)
        if(TARGET SDL3_ttf::SDL3_ttf)
            target_compile_definitions(platform_host PRIVATE REDEN_HAVE_TTF)
            target_link_libraries(platform_host PRIVATE SDL3_ttf::SDL3_ttf)
        endif()
    elseif(REDEN_PLATFORM_BACKEND STREQUAL "X11")
        target_compile_definitions(platform_host PRIVATE REDEN_BACKEND_X11=1)
        if(NOT MSVC)
            target_link_libraries(platform_host PRIVATE ${CMAKE_DL_LIBS})
        endif()
    elseif(REDEN_PLATFORM_BACKEND STREQUAL "WIN32")
        target_compile_definitions(platform_host PRIVATE REDEN_BACKEND_WIN32=1)
        target_link_libraries(platform_host PRIVATE user32 gdi32 advapi32 bcrypt shell32 ucrtbase msvcrt kernel32)
        if(NOT MSVC)
            target_link_options(platform_host PRIVATE "-nostdlib" "-Wl,--entry=reden_entry" "-Wl,--stack,16777216")
        endif()
    else()
        target_compile_definitions(platform_host PRIVATE REDEN_BACKEND_HEADLESS=1)
    endif()
    add_custom_command(TARGET platform_host POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            "-DHOST_FILE=$<TARGET_FILE:platform_host>"
            "-DHOST_FILE_REL=bin/platform-host"
            "-DMETA_FILE=${CMAKE_BINARY_DIR}/platform-host.meta.real"
            "-DHOST_VERSION=${REDEN_PLATFORM_HOST_VERSION}"
            "-DTARGET_TRIPLE=${REDEN_TARGET_TRIPLE}"
            "-DBACKEND=${REDEN_PLATFORM_BACKEND}"
            "-DHOST_ABI=${REDEN_PLATFORM_HOST_ABI}"
            "-DCAPABILITIES=${REDEN_PLATFORM_HOST_CAPABILITIES}"
            -P "${CMAKE_SOURCE_DIR}/cmake/WritePlatformHostMeta.cmake"
        COMMENT "Writing platform-host metadata manifest"
        VERBATIM)
    if(CMAKE_CROSSCOMPILING)
        if(REDEN_PLATFORM_BACKEND STREQUAL "WIN32")
            find_program(REDEN_WINE NAMES wine wine64)
            if(REDEN_WINE)
                add_test(NAME PlatformHostArtifactTest
                    COMMAND sh "${CMAKE_SOURCE_DIR}/tests/platform_host_test.sh"
                            "$<TARGET_FILE:platform_host>"
                            "${CMAKE_BINARY_DIR}/platform-host.meta.real"
                            "${REDEN_PLATFORM_HOST_VERSION}"
                            "${REDEN_TARGET_TRIPLE}"
                            "${REDEN_WINE}"
                            "${REDEN_PLATFORM_BACKEND}")
                set_tests_properties(PlatformHostArtifactTest PROPERTIES
                    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 90)
            endif()
        endif()
    else()
        add_test(NAME PlatformHostArtifactTest
            COMMAND sh "${CMAKE_SOURCE_DIR}/tests/platform_host_test.sh"
                    "$<TARGET_FILE:platform_host>"
                    "${CMAKE_BINARY_DIR}/platform-host.meta.real"
                    "${REDEN_PLATFORM_HOST_VERSION}"
                    "${REDEN_TARGET_TRIPLE}"
                    ""
                    "${REDEN_PLATFORM_BACKEND}")
        set_tests_properties(PlatformHostArtifactTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30)
    endif()
    if(REDEN_PLATFORM_BACKEND STREQUAL "WIN32" AND REDEN_WINE)
        if(REDEN_HOST_REDSTONE)
            set(REDEN_WIN32_HOST_REDSTONE "${REDEN_HOST_REDSTONE}")
        else()
            foreach(candidate
                    "${CMAKE_SOURCE_DIR}/build/linux-headless-release/bin/redstone"
                    "${CMAKE_SOURCE_DIR}/build/linux-debug/bin/redstone"
                    "${CMAKE_SOURCE_DIR}/build/linux-release/bin/redstone"
                    "${CMAKE_SOURCE_DIR}/build/linux-headless/bin/redstone"
                    "${CMAKE_SOURCE_DIR}/build/linux-x11/bin/redstone")
                if(EXISTS "${candidate}")
                    set(REDEN_WIN32_HOST_REDSTONE "${candidate}")
                    break()
                endif()
            endforeach()
        endif()
        if(REDEN_WIN32_HOST_REDSTONE AND EXISTS "${REDEN_WIN32_HOST_REDSTONE}")
            add_test(NAME PlatformHostBundleTest
                COMMAND sh "${CMAKE_SOURCE_DIR}/tests/platform_host_bundle_test.sh"
                        "${REDEN_WIN32_HOST_REDSTONE}"
                        "$<TARGET_FILE:platform_host>"
                        "${REDEN_TARGET_TRIPLE}"
                        "${REDEN_WINE}")
            set_tests_properties(PlatformHostBundleTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 150)
        endif()
    endif()
endif()

enable_testing()

if(CMAKE_CROSSCOMPILING)
    set(REDEN_TEST_TIMEOUT 180)
else()
    set(REDEN_TEST_TIMEOUT 30)
endif()

# Red Stone Forge: native REAL compiler rsfrg command-line driver.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    set(REDSTONE_BIN "${CMAKE_BINARY_DIR}/bin/redstone")
    set(REDSTONE_ASM "${CMAKE_BINARY_DIR}/bin/redstone.s")
    set(REDSTONE_COMPILER_SOURCES
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/abi.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/reader.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/load.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/macro.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/eval.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/expand.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/core.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/resolve.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/ir.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/optimize.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/closure.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/targets.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/package.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/x86_64.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/x86_asm.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/elf64.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/aarch64_asm.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/aarch64.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/riscv_asm.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/riscv64.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/pe64.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/cli.real
        ${CMAKE_SOURCE_DIR}/compiler/redstoneforge/redstone.real
        ${CMAKE_SOURCE_DIR}/tests/rsfrg_stage1_compile_asm.real
        ${CMAKE_SOURCE_DIR}/tests/rsfrg_stage1_assemble_elf.real)
    add_custom_command(
        OUTPUT "${REDSTONE_BIN}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin"
        COMMAND sh -c "ulimit -s 262144 2>/dev/null || true; exec \"$@\""
                rsf-bootstrap
                ${CMAKE_COMMAND} -E env
                "RSFRG_SRC=${CMAKE_SOURCE_DIR}/compiler/redstoneforge/redstone.real"
                "RSFRG_ASM=${REDSTONE_ASM}"
                "$<TARGET_FILE:game>" --headless --ticks 1
                "${CMAKE_SOURCE_DIR}/tests/rsfrg_stage1_compile_asm.real"
        COMMAND sh -c "ulimit -s 262144 2>/dev/null || true; exec \"$@\""
                rsf-bootstrap
                ${CMAKE_COMMAND} -E env
                "RSFRG_ASM=${REDSTONE_ASM}"
                "RSFRG_OUT=${REDSTONE_BIN}"
                "$<TARGET_FILE:game>" --headless --ticks 1
                "${CMAKE_SOURCE_DIR}/tests/rsfrg_stage1_assemble_elf.real"
        COMMAND chmod +x "${REDSTONE_BIN}"
        DEPENDS game ${REDSTONE_COMPILER_SOURCES}
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building Red Stone Forge CLI (${REDSTONE_BIN})"
        VERBATIM)
    if(REDEN_BUILD_REDSTONE)
        add_custom_target(redstone ALL DEPENDS "${REDSTONE_BIN}")
    else()
        add_custom_target(redstone DEPENDS "${REDSTONE_BIN}")
    endif()
    set(REAL_RUNTIME_NATIVE_BIN "${CMAKE_BINARY_DIR}/bin/real-runtime-native")
    add_custom_command(
        OUTPUT "${REAL_RUNTIME_NATIVE_BIN}"
        COMMAND sh -c "ulimit -s 262144 2>/dev/null || true; exec \"$@\""
                rsfrg-native-runtime
                "${REDSTONE_BIN}" --elf
                "${CMAKE_SOURCE_DIR}/arbiter/real/runtime_native.real"
                "${REAL_RUNTIME_NATIVE_BIN}"
        COMMAND chmod +x "${REAL_RUNTIME_NATIVE_BIN}"
        DEPENDS "${REDSTONE_BIN}"
                "${CMAKE_SOURCE_DIR}/arbiter/real/runtime_native.real"
                "${CMAKE_SOURCE_DIR}/arbiter/real/runtime_native_shims.real"
                "${CMAKE_SOURCE_DIR}/arbiter/real/runtime.real"
                "${CMAKE_SOURCE_DIR}/arbiter/real/runtime_host.real"
                "${CMAKE_SOURCE_DIR}/compiler/redstoneforge/rvm_runtime.real"
                "${CMAKE_SOURCE_DIR}/compiler/redstoneforge/eval.real"
                "${CMAKE_SOURCE_DIR}/compiler/redstoneforge/expand.real"
                "${CMAKE_SOURCE_DIR}/compiler/redstoneforge/macro.real"
                "${CMAKE_SOURCE_DIR}/compiler/redstoneforge/reader.real"
                "${CMAKE_SOURCE_DIR}/compiler/redstoneforge/load.real"
                "${CMAKE_SOURCE_DIR}/compiler/real_world_build.real"
                "${CMAKE_SOURCE_DIR}/compiler/real_build.real"
                "${CMAKE_SOURCE_DIR}/compiler/real_expr_compiler.real"
                "${CMAKE_SOURCE_DIR}/compiler/rvasm.real"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building REAL native runtime seed (${REAL_RUNTIME_NATIVE_BIN})"
        VERBATIM)
    add_custom_target(real-runtime-native ALL DEPENDS "${REAL_RUNTIME_NATIVE_BIN}")
    add_dependencies(real-runtime-native redstone)
    add_custom_target(redstone-test
        COMMAND sh "${CMAKE_SOURCE_DIR}/tests/redstone_cli_test.sh" "${REDSTONE_BIN}"
        DEPENDS redstone
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Testing Red Stone Forge CLI"
        VERBATIM)
    add_custom_target(redstone-parity
        COMMAND sh "${CMAKE_SOURCE_DIR}/tests/redstone_parity_test.sh"
                "$<TARGET_FILE:game>" "${REDSTONE_BIN}"
        DEPENDS redstone
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Running Red Stone Forge parity suite"
        VERBATIM)
    if(REDEN_BUILD_REDSTONE)
        add_test(NAME RedstoneCliTest
                 COMMAND sh "${CMAKE_SOURCE_DIR}/tests/redstone_cli_test.sh" "${REDSTONE_BIN}")
        set_tests_properties(RedstoneCliTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)
        add_test(NAME RedstoneParityTest
                 COMMAND sh "${CMAKE_SOURCE_DIR}/tests/redstone_parity_test.sh"
                         "$<TARGET_FILE:game>" "${REDSTONE_BIN}")
        set_tests_properties(RedstoneParityTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 180)
        if(NOT CMAKE_CROSSCOMPILING AND TARGET platform_host)
            add_test(NAME PlatformHostBundleTest
                     COMMAND sh "${CMAKE_SOURCE_DIR}/tests/platform_host_bundle_test.sh"
                             "${REDSTONE_BIN}" "$<TARGET_FILE:platform_host>"
                             "${REDEN_TARGET_TRIPLE}")
            set_tests_properties(PlatformHostBundleTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 60)
        endif()
        find_program(REDEN_QEMU_AARCH64 NAMES qemu-aarch64 qemu-aarch64-static)
        if(REDEN_QEMU_AARCH64)
            add_test(NAME RedstoneAarch64CliTest
                     COMMAND sh "${CMAKE_SOURCE_DIR}/tests/redstone_aarch64_cli_test.sh"
                             "${REDSTONE_BIN}" "${REDEN_QEMU_AARCH64}")
            set_tests_properties(RedstoneAarch64CliTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)
        endif()
        find_program(REDEN_QEMU_RISCV64 NAMES qemu-riscv64 qemu-riscv64-static)
        if(REDEN_QEMU_RISCV64)
            add_test(NAME RedstoneRiscv64CliTest
                     COMMAND sh "${CMAKE_SOURCE_DIR}/tests/redstone_riscv64_cli_test.sh"
                             "${REDSTONE_BIN}" "${REDEN_QEMU_RISCV64}")
            set_tests_properties(RedstoneRiscv64CliTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 240)
        endif()
        find_program(REDEN_WINE NAMES wine wine64)
        if(REDEN_WINE)
            add_test(NAME RedstoneWindowsCliTest
                     COMMAND sh "${CMAKE_SOURCE_DIR}/tests/redstone_windows_cli_test.sh"
                             "${REDSTONE_BIN}" "${REDEN_WINE}")
            set_tests_properties(RedstoneWindowsCliTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 240)
        endif()
        find_program(REDEN_AARCH64_CC NAMES aarch64-linux-gnu-gcc)
        if(REDEN_QEMU_AARCH64 AND REDEN_AARCH64_CC)
            if(DEFINED ENV{AARCH64_SYSROOT} AND NOT "$ENV{AARCH64_SYSROOT}" STREQUAL "")
                set(REDEN_AARCH64_SYSROOT "$ENV{AARCH64_SYSROOT}")
            else()
                set(REDEN_AARCH64_SYSROOT "/usr/aarch64-linux-gnu")
            endif()
            add_test(NAME RedstoneWindowsArm64CliTest
                     COMMAND sh "${CMAKE_SOURCE_DIR}/tests/redstone_windows_arm64_cli_test.sh"
                             "${REDSTONE_BIN}" "${REDEN_AARCH64_CC}"
                             "${REDEN_QEMU_AARCH64}" "${REDEN_AARCH64_SYSROOT}")
            set_tests_properties(RedstoneWindowsArm64CliTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 240)
        endif()
    endif()
else()
    message(STATUS "Red Stone Forge CLI target requires Linux x86-64; skipping")
endif()

function(reden_add_real_test name file)
    add_test(NAME ${name} COMMAND game --headless --ticks 1 ${file})
    set_tests_properties(${name} PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT ${REDEN_TEST_TIMEOUT})
endfunction()

if(NOT (CMAKE_CROSSCOMPILING AND WIN32))
    # The minimal windows-wine cross build links only freestanding targets
    # with explicit Win32 import libraries; C test executables rely on the
    # host CRT and are not part of that cross-host test surface.
    add_executable(gc_profile_test tests/gc_profile_test.c)
    target_link_libraries(gc_profile_test PRIVATE arbiter)
    add_test(NAME GCProfileTest COMMAND gc_profile_test)

    add_executable(render_driver_test tests/render_driver_test.c)
    target_link_libraries(render_driver_test PRIVATE anima)
    add_test(NAME RenderDriverTest COMMAND render_driver_test)

    add_executable(platform_driver_test tests/platform_driver_test.c)
    target_link_libraries(platform_driver_test PRIVATE anima)
    add_test(NAME PlatformDriverTest COMMAND platform_driver_test)

    add_executable(draw_stack_bindings_test tests/draw_stack_bindings_test.c)
    target_link_libraries(draw_stack_bindings_test PRIVATE anima arbiter)
    target_include_directories(draw_stack_bindings_test PRIVATE
        anima/include
        "${REDEN_C_ARCHIVE_DIR}/anima/include"
        "${REDEN_C_ARCHIVE_DIR}/arbiter/include")
    add_test(NAME DrawStackBindingsTest COMMAND draw_stack_bindings_test)
endif()

if(REDEN_PLATFORM_BACKEND STREQUAL "X11")
    add_executable(x11_platform_test tests/x11_platform_test.c)
    target_link_libraries(x11_platform_test PRIVATE anima)
    add_test(NAME X11PlatformTest COMMAND x11_platform_test)
endif()

if(NOT CMAKE_CROSSCOMPILING)
    if(TARGET SDL3::SDL3)
        add_executable(performance_interactive_test tests/performance_interactive_test.c)
        target_include_directories(performance_interactive_test PRIVATE
            anima/include
            "${REDEN_C_ARCHIVE_DIR}/anima/include"
            "${REDEN_C_ARCHIVE_DIR}/arbiter/include")
        target_link_libraries(performance_interactive_test PRIVATE anima arbiter SDL3::SDL3)
        add_test(NAME PerformanceLogTest COMMAND sh "${CMAKE_SOURCE_DIR}/tests/performance_log_test.sh"
            $<TARGET_FILE:game> $<TARGET_FILE:performance_interactive_test>)
    else()
        add_test(NAME PerformanceLogTest COMMAND sh "${CMAKE_SOURCE_DIR}/tests/performance_log_test.sh"
            $<TARGET_FILE:game>)
    endif()
    set_tests_properties(PerformanceLogTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30)

    add_test(NAME ArbiterRedenCommandTest COMMAND sh "${CMAKE_SOURCE_DIR}/tests/cli_console_test.sh"
        $<TARGET_FILE:game>)
    set_tests_properties(ArbiterRedenCommandTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 60)
    add_test(NAME ArbiterRedenCommandMenuTest COMMAND sh "${CMAKE_SOURCE_DIR}/tests/cli_menu_test.sh"
        $<TARGET_FILE:game>)
    set_tests_properties(ArbiterRedenCommandMenuTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 60)
endif()
reden_add_real_test(ArbiterRedenCommandMenuLogicTest tests/cli_menu_test.real)
set_tests_properties(ArbiterRedenCommandMenuLogicTest PROPERTIES TIMEOUT ${REDEN_TEST_TIMEOUT})

reden_add_real_test(CharacterEditorLogicTest character-editor/logic-test.real)
reden_add_real_test(UIControlsGalleryTest tests/ui_controls_gallery.real)
reden_add_real_test(HtmlUiTest tests/html_ui_test.real)
reden_add_real_test(RuntimeHostLoopTest tests/runtime_host_loop_test.real)
set_tests_properties(RuntimeHostLoopTest PROPERTIES
    PASS_REGULAR_EXPRESSION "RUNTIME-HOST-LOOP-OK")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    add_test(NAME RuntimeHostBridgeTest
        COMMAND "${REAL_RUNTIME_NATIVE_BIN}" tests/runtime_host_bridge_test.real)
    set_tests_properties(RuntimeHostBridgeTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30
        PASS_REGULAR_EXPRESSION "RUNTIME-HOST-BRIDGE-OK")
else()
    reden_add_real_test(RuntimeHostBridgeTest tests/runtime_host_bridge_test.real)
    set_tests_properties(RuntimeHostBridgeTest PROPERTIES
        PASS_REGULAR_EXPRESSION "RUNTIME-HOST-BRIDGE-OK")
endif()
reden_add_real_test(RedstoneCliWindowTest tests/redstone_cli_window_test.real)
set_tests_properties(RedstoneCliWindowTest PROPERTIES
    ENVIRONMENT "REDEN_CACHE_DIR=${CMAKE_BINARY_DIR}/test-cache-redstone"
    TIMEOUT 600)
reden_add_real_test(REALLanguageTest tests/real_language_test.real)
reden_add_real_test(REALITYTest tests/reality_test.real)
reden_add_real_test(RvasmArithmeticTest tests/rvasm_test.real)
reden_add_real_test(RvasmDebugTest tests/rvasm_debug_test.real)
reden_add_real_test(RvasmEditorTest tests/rvasm_editor_test.real)
set_tests_properties(RvasmEditorTest PROPERTIES TIMEOUT 90)
reden_add_real_test(RealExpressionCompilerTest tests/real_expr_compiler_test.real)
reden_add_real_test(RealBuildProjectTest tests/real_build_test.real)
set_tests_properties(RealBuildProjectTest PROPERTIES TIMEOUT 90)
reden_add_real_test(RvmLargeGlobalsTest tests/rvm_large_globals_test.real)
reden_add_real_test(BealCompilerPocTest tests/beal_compiler_poc_test.real)
reden_add_real_test(RsfrgReaderTest tests/rsfrg_reader_test.real)
set_tests_properties(RsfrgReaderTest PROPERTIES TIMEOUT 90)
reden_add_real_test(RsfrgCoreTest tests/rsfrg_core_test.real)
set_tests_properties(RsfrgCoreTest PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgResolveTest tests/rsfrg_resolve_test.real)
set_tests_properties(RsfrgResolveTest PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgExpandTest tests/rsfrg_expand_test.real)
set_tests_properties(RsfrgExpandTest PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgMacroTest tests/rsfrg_macro_test.real)
set_tests_properties(RsfrgMacroTest PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgAnfTest tests/rsfrg_anf_test.real)
set_tests_properties(RsfrgAnfTest PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgOptimizeTest tests/rsfrg_optimize_test.real)
set_tests_properties(RsfrgOptimizeTest PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgClosureTest tests/rsfrg_closure_test.real)
set_tests_properties(RsfrgClosureTest PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgAbiTest tests/rsfrg_abi_test.real)
set_tests_properties(RsfrgAbiTest PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgTargetsTest tests/rsfrg_targets_test.real)
set_tests_properties(RsfrgTargetsTest PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgPackageTest tests/rsfrg_package_test.real)
set_tests_properties(RsfrgPackageTest PROPERTIES TIMEOUT 60)
reden_add_real_test(RsfrgAarch64Test tests/rsfrg_aarch64_test.real)
set_tests_properties(RsfrgAarch64Test PROPERTIES TIMEOUT 240)
reden_add_real_test(RsfrgRiscv64Test tests/rsfrg_riscv64_test.real)
set_tests_properties(RsfrgRiscv64Test PROPERTIES TIMEOUT 240)
reden_add_real_test(RsfrgPe64Test tests/rsfrg_pe64_test.real)
set_tests_properties(RsfrgPe64Test PROPERTIES TIMEOUT 120)
reden_add_real_test(RsfrgWindowsArm64Test tests/rsfrg_windows_arm64_test.real)
set_tests_properties(RsfrgWindowsArm64Test PROPERTIES TIMEOUT 240)
reden_add_real_test(RsfrgX86_64Test tests/rsfrg_x86_64_test.real)
set_tests_properties(RsfrgX86_64Test PROPERTIES TIMEOUT 30)
reden_add_real_test(RsfrgElf64Test tests/rsfrg_elf64_test.real)
set_tests_properties(RsfrgElf64Test PROPERTIES TIMEOUT 480)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    add_test(NAME RsfrgSyscallsNativeTest COMMAND sh "${CMAKE_SOURCE_DIR}/tests/rsfrg_syscalls_native_test.sh"
        $<TARGET_FILE:game>)
    set_tests_properties(RsfrgSyscallsNativeTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)
    add_test(NAME RsfrgGcTest COMMAND sh "${CMAKE_SOURCE_DIR}/tests/rsfrg_gc_test.sh"
        $<TARGET_FILE:game>)
    set_tests_properties(RsfrgGcTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)
    add_test(NAME RsfrgLatchNativeTest COMMAND sh "${CMAKE_SOURCE_DIR}/tests/rsfrg_latch_native_test.sh"
        $<TARGET_FILE:game>)
    set_tests_properties(RsfrgLatchNativeTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 180)
    add_test(NAME RsfrgHostRuntimeTest COMMAND sh "${CMAKE_SOURCE_DIR}/tests/rsfrg_host_runtime_test.sh"
        $<TARGET_FILE:game>)
    set_tests_properties(RsfrgHostRuntimeTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 180)
    add_test(NAME RsfrgStage1InlineTest COMMAND sh "${CMAKE_SOURCE_DIR}/tests/rsfrg_stage1_spike.sh"
        $<TARGET_FILE:game>)
    set_tests_properties(RsfrgStage1InlineTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120
        ENVIRONMENT "STAGE1_FAST=1")
endif()
reden_add_real_test(EngineSourceViewerTest tests/engine_source_viewer_test.real)
reden_add_real_test(EngineReplTest tests/engine_repl_test.real)
reden_add_real_test(LoadingWindowTest tests/loading_window_test.real)
reden_add_real_test(LauncherWorldWorkbenchTest tests/launcher_world_workbench_test.real)
set_tests_properties(LauncherWorldWorkbenchTest PROPERTIES
    ENVIRONMENT "REDEN_WORLDS_DIR=${CMAKE_SOURCE_DIR}/tests/fixtures;REDEN_CONFIG_DIR=${CMAKE_BINARY_DIR}/test-config-launcher"
    TIMEOUT 60)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    add_test(NAME RuntimeBootstrapParityTest
        COMMAND sh "${CMAKE_SOURCE_DIR}/tests/runtime_bootstrap_parity_test.sh"
                "$<TARGET_FILE:game>" "${REAL_RUNTIME_NATIVE_BIN}"
                tests/runtime_bootstrap_test.real)
    set_tests_properties(RuntimeBootstrapParityTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 60)
    add_test(NAME RuntimeLauncherParityTest
        COMMAND sh "${CMAKE_SOURCE_DIR}/tests/runtime_launcher_parity_test.sh"
                "$<TARGET_FILE:game>" "${REAL_RUNTIME_NATIVE_BIN}"
                tests/runtime_launcher_parity_test.real)
    set_tests_properties(RuntimeLauncherParityTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)
    add_test(NAME RuntimeMacroParityTest
        COMMAND sh "${CMAKE_SOURCE_DIR}/tests/runtime_macro_parity_test.sh"
                "$<TARGET_FILE:game>" "${REAL_RUNTIME_NATIVE_BIN}"
                tests/runtime_macro_parity_test.real)
    set_tests_properties(RuntimeMacroParityTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 60)
    add_test(NAME RuntimeEngineWorldNativeTest
        COMMAND sh "${CMAKE_SOURCE_DIR}/tests/runtime_engine_world_test.sh"
                "${REAL_RUNTIME_NATIVE_BIN}")
    set_tests_properties(RuntimeEngineWorldNativeTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 150)
endif()
if(NOT CMAKE_CROSSCOMPILING)
    add_test(NAME RealSelfHostTest COMMAND game --headless --ticks 1 tests/real_selfhost_test.real)
    set_tests_properties(RealSelfHostTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 1800)
    add_test(NAME RealSelfHostStage2Test COMMAND game --headless --ticks 1 tests/real_selfhost_stage2_test.real)
    set_tests_properties(RealSelfHostStage2Test PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 2400)
endif()
add_test(NAME VesselTest COMMAND game --headless --ticks 1 --project tests/fixtures/vessel-world tests/vessel_test.real)
set_tests_properties(VesselTest PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30
    ENVIRONMENT "REDEN_SAVE_DIR=${CMAKE_BINARY_DIR}/test-saves")
add_test(NAME ProjectManifestTest COMMAND game --headless --ticks 1 --project tests/fixtures/vessel-world)
add_test(NAME CompiledProjectManifestTest COMMAND game --headless --ticks 2 --project tests/fixtures/compiler-world)
set_tests_properties(CompiledProjectManifestTest PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30
    PASS_REGULAR_EXPRESSION "Running compiled (project|engine world)")
add_test(NAME CompiledProjectParityTest
    COMMAND sh "${CMAKE_SOURCE_DIR}/tests/compiled_project_parity_test.sh"
            "$<TARGET_FILE:game>")
set_tests_properties(CompiledProjectParityTest PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)
set_tests_properties(ProjectManifestTest PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30)

if(TARGET SDL3::SDL3)
    add_test(NAME CharacterEditorRenderTest COMMAND game character-editor/render-test.real)
    add_test(NAME ImageRenderTest COMMAND game examples/game/image_render_test.real)
    set_tests_properties(CharacterEditorRenderTest ImageRenderTest PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30)
    if(NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN)
        add_test(NAME RuntimeHostLoopSdlTest
            COMMAND sh "${CMAKE_SOURCE_DIR}/tests/runtime_host_loop_sdl_test.sh"
                    "$<TARGET_FILE:game>")
        set_tests_properties(RuntimeHostLoopSdlTest PROPERTIES
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 90)
    endif()
    if(NOT CMAKE_CROSSCOMPILING AND NOT EMSCRIPTEN AND
       CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
       CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
        add_test(NAME NativeRuntimeSdlTest
            COMMAND sh "${CMAKE_SOURCE_DIR}/tests/native_runtime_sdl_test.sh"
                    "$<TARGET_FILE:game>")
        set_tests_properties(NativeRuntimeSdlTest PROPERTIES
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)
    endif()
endif()
