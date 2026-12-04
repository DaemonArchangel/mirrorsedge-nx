# Asset-free smoke test for the vendored FFmpeg header generator.
cmake_minimum_required(VERSION 3.25)
if(NOT DEFINED OUT)
    message(FATAL_ERROR "Set OUT to a scratch directory")
endif()
get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(SOURCE "${ROOT}/sdk/thirdparty/FFmpeg")
include("${ROOT}/sdk/thirdparty/ffmpeg-overlay/prepare_headers.cmake")
foreach(pair IN ITEMS linux/x86_64 linux/aarch64 switch/aarch64 windows/x86_64 macos/aarch64)
    string(REPLACE "/" ";" parts "${pair}")
    list(GET parts 0 platform)
    list(GET parts 1 arch)
    set(dest "${OUT}/${pair}")
    rex_prepare_ffmpeg_headers("${SOURCE}" "${dest}" "${platform}" "${arch}")
    file(READ "${dest}/config.h" config)
    file(READ "${dest}/libavutil/avconfig.h" avconfig)
    file(READ "${dest}/libavutil/ffversion.h" version)
    if(NOT config MATCHES "config_${platform}_${arch}.h" OR
       NOT config MATCHES "config_masseffect_wmv3.h" OR
       NOT avconfig MATCHES "AV_HAVE_BIGENDIAN 0" OR
       NOT avconfig MATCHES "AV_HAVE_FAST_UNALIGNED 1" OR
       NOT version MATCHES "4[.]4-rexglue")
        message(FATAL_ERROR "Invalid generated headers for ${pair}")
    endif()
endforeach()
message(STATUS "FFmpeg header configuration smoke checks passed")
