# Restore only the ignored headers for the vendored FFmpeg 4.4 fork.
# Its checked-in configs already describe target CPU capabilities and codecs.
function(rex_prepare_ffmpeg_headers source output platform arch)
    set(_config "config_${platform}_${arch}.h")
    if(NOT EXISTS "${source}/${_config}" OR NOT EXISTS "${source}/config_masseffect_wmv3.h")
        message(FATAL_ERROR "Missing vendored FFmpeg configuration: ${_config}")
    endif()
    file(MAKE_DIRECTORY "${output}/libavutil")
    # configure's HAVE_LIST_PUB is exactly bigendian and fast_unaligned.
    # Switch includes the Linux AArch64 config, with OS-specific overrides.
    if(platform STREQUAL "switch")
        set(_base "${source}/config_linux_aarch64.h")
    else()
        set(_base "${source}/${_config}")
    endif()
    file(STRINGS "${_base}" _endian REGEX "^#define HAVE_BIGENDIAN [01]$")
    file(STRINGS "${_base}" _unaligned REGEX "^#define HAVE_FAST_UNALIGNED [01]$")
    if(NOT _endian OR NOT _unaligned)
        message(FATAL_ERROR "Missing FFmpeg public architecture macros: ${_base}")
    endif()
    string(REPLACE "HAVE_BIGENDIAN" "AV_HAVE_BIGENDIAN" _endian "${_endian}")
    string(REPLACE "HAVE_FAST_UNALIGNED" "AV_HAVE_FAST_UNALIGNED" _unaligned "${_unaligned}")
    file(STRINGS "${source}/RELEASE" _release LIMIT_COUNT 1)
    if(NOT _release MATCHES "^[0-9]+[.][0-9]+([.][0-9]+)?$")
        message(FATAL_ERROR "Unexpected vendored FFmpeg release: ${_release}")
    endif()
    # file(CONFIGURE) only changes the file if its content changes.
    file(CONFIGURE OUTPUT "${output}/config.h" CONTENT
        "#pragma once\n#include \"${_config}\"\n#include \"config_masseffect_wmv3.h\"\n" @ONLY)
    file(CONFIGURE OUTPUT "${output}/libavutil/avconfig.h" CONTENT
        "#pragma once\n${_endian}\n${_unaligned}\n" @ONLY)
    file(CONFIGURE OUTPUT "${output}/libavutil/ffversion.h" CONTENT
        "#pragma once\n#define FFMPEG_VERSION \"${_release}-rexglue\"\n" @ONLY)
endfunction()
