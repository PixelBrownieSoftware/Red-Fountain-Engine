# Writes a structured REAL metadata manifest for the built platform host.
# Required -D inputs: HOST_FILE META_FILE HOST_VERSION TARGET_TRIPLE BACKEND HOST_ABI CAPABILITIES
if(NOT DEFINED HOST_FILE OR NOT EXISTS "${HOST_FILE}")
    message(FATAL_ERROR "platform host artifact is missing: ${HOST_FILE}")
endif()
if(NOT DEFINED BACKEND OR "${BACKEND}" STREQUAL "")
    set(BACKEND "unknown")
endif()
file(SIZE "${HOST_FILE}" HOST_BYTES)
if(NOT DEFINED HOST_FILE_REL OR "${HOST_FILE_REL}" STREQUAL "")
    set(HOST_FILE_REL "bin/platform-host")
endif()
file(SHA256 "${HOST_FILE}" HOST_SHA256)
file(WRITE "${META_FILE}"
"(platform-host\n"
"  (id \"red-fountain-platform-host\")\n"
"  (version \"${HOST_VERSION}\")\n"
"  (target \"${TARGET_TRIPLE}\")\n"
"  (backend \"${BACKEND}\")\n"
"  (abi ${HOST_ABI})\n"
"  (capabilities ${CAPABILITIES})\n"
"  (file \"${HOST_FILE_REL}\")\n"
"  (bytes ${HOST_BYTES})\n"
"  (sha256 \"${HOST_SHA256}\")\n"
")\n")
message(STATUS "Platform host metadata: ${META_FILE} (${HOST_SHA256})")
