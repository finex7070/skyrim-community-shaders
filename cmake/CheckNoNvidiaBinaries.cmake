# Fails when a directory contains NVIDIA Streamline or NGX binaries.
#
# The package ships no NVIDIA DLLs: users download Streamline (sl.*.dll) and the DLSS / DLSS
# Frame Generation providers (nvngx_*.dll) themselves and place them in
# Data/Shaders/Upscaling/Streamline-DLSSG. This check runs on the source tree at configure time
# and on the AIO staging folder before it is archived.
#
# Usage: cmake -DCHECK_DIR=<dir> -P CheckNoNvidiaBinaries.cmake

if(NOT DEFINED CHECK_DIR OR CHECK_DIR STREQUAL "")
    message(FATAL_ERROR "CheckNoNvidiaBinaries: CHECK_DIR is not set")
endif()

if(NOT EXISTS "${CHECK_DIR}")
    return()
endif()

file(
    GLOB_RECURSE _nvidia_binaries
    LIST_DIRECTORIES FALSE
    "${CHECK_DIR}/sl.*.dll"
    "${CHECK_DIR}/nvngx_*.dll"
)

if(_nvidia_binaries)
    list(JOIN _nvidia_binaries "\n  " _nvidia_list)
    message(
        FATAL_ERROR
        "NVIDIA binaries must not be packaged; users provide them themselves "
        "(see features/Upscaling/Shaders/Upscaling/Streamline-DLSSG/README.txt):\n  ${_nvidia_list}"
    )
endif()
