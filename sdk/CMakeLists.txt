# ReXGlue SDK - Xbox 360 Recompilation Toolkit
cmake_minimum_required(VERSION 3.25)

if(APPLE)
    set(REXGLUE_LANGUAGES C CXX OBJC OBJCXX)
else()
    set(REXGLUE_LANGUAGES C CXX)
endif()

project(ReXGlue
    VERSION 0.10.0
    LANGUAGES ${REXGLUE_LANGUAGES}
    DESCRIPTION "Xbox 360 Recompilation SDK"
)
# Floor only: bump MAJOR.MINOR for API changes. Patch is derived from git tags
# in cmake/rex_version.cmake. See docs/RELEASING.md.

#==========================================================
# Build Options
#==========================================================
option(REXGLUE_BUILD_TESTS       "Build PPC instruction and unit tests" OFF)
option(REXGLUE_ENABLE_SANITIZERS "Enable UndefinedBehaviorSanitizer" OFF)
option(REXGLUE_ENABLE_FIDELITYFX "Enable optional AMD FidelityFX integration (experimental)" OFF)
option(REXGLUE_ENABLE_TRACY                "Enable Tracy profiler integration" ON)
option(REXGLUE_ENABLE_PERF_COUNTERS        "Enable lightweight perf counter registry and overlay" ON)
option(REXGLUE_PLATFORM_SWITCH             "Build for Nintendo Switch (devkitA64 + libnx; set by the toolchain file)" OFF)
# Propagate profiling defines globally (compiled out in Release)
if(REXGLUE_ENABLE_TRACY)
    add_compile_definitions($<$<NOT:$<CONFIG:Release>>:REXGLUE_ENABLE_PROFILING>)
endif()
if(REXGLUE_ENABLE_PERF_COUNTERS)
    add_compile_definitions($<$<NOT:$<CONFIG:Release>>:REXGLUE_ENABLE_PERF_COUNTERS>)
endif()

# Graphics backend selection
# D3D12: Windows only, ON by default.
# Vulkan: Cross-platform, ON by default on Linux, OFF by default on Windows.
if(WIN32)
    option(REXGLUE_USE_D3D12  "Enable D3D12 graphics backend" ON)
    option(REXGLUE_USE_VULKAN "Enable Vulkan graphics backend" OFF)
else()
    set(REXGLUE_USE_D3D12 OFF)
    option(REXGLUE_USE_VULKAN "Enable Vulkan graphics backend" ON)
endif()

if(NOT REXGLUE_USE_D3D12 AND NOT REXGLUE_USE_VULKAN)
    message(FATAL_ERROR "At least one graphics backend must be enabled (REXGLUE_USE_D3D12 or REXGLUE_USE_VULKAN)")
endif()

if (REXGLUE_ENABLE_FIDELITYFX AND
    NOT (REXGLUE_USE_VULKAN OR REXGLUE_USE_D3D12))
    message(FATAL_ERROR
        "REXGLUE_ENABLE_FIDELITYFX requires at least one graphics backend")
endif()

# Root of the SDK source tree
set(REXGLUE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")

# SDK install support
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/rexglue_helpers.cmake)
if(REXGLUE_PLATFORM_SWITCH)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/rexglue_switch.cmake)
endif()

if(UNIX AND NOT APPLE)
    # Keep installed binaries self-contained by resolving shared libs relative
    # to the install prefix (for example, bin -> ../lib).
    set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
    list(APPEND CMAKE_INSTALL_RPATH
        "$ORIGIN"
        "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}"
    )
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON)
elseif(APPLE)
    # Use loader-relative install names on macOS so installed binaries remain
    # self-contained within the install prefix.
    list(APPEND CMAKE_INSTALL_RPATH
        "@loader_path"
        "@loader_path/../${CMAKE_INSTALL_LIBDIR}"
    )
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON)
endif()

# Enforce a Clang toolchain (LLVM Clang or Apple's Clang). Nintendo Switch is
# the exception: devkitA64 only ships GCC, which builds the whole runtime and,
# with the DEFINE_REX_FUNC fix in pch_h.inja, the generated code.
if(REXGLUE_PLATFORM_SWITCH)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR "The Nintendo Switch build uses devkitA64's GCC (switch-devkitA64.cmake toolchain)")
    endif()
elseif(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$")
    message(FATAL_ERROR "ReXGlue requires the Clang compiler (LLVM Clang or AppleClang). Please set CMAKE_CXX_COMPILER to clang++")
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS "18.0")
        message(FATAL_ERROR "ReXGlue requires Clang 18 or newer (found ${CMAKE_CXX_COMPILER_VERSION})")
    endif()
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS "16.0")
        message(FATAL_ERROR "ReXGlue requires AppleClang 16 or newer / Xcode 16+ for C++23 support (found ${CMAKE_CXX_COMPILER_VERSION})")
    endif()
endif()

# Enforce x64 architecture
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "ReXGlue only supports 64‑bit architectures (x86_64 or ARM64)")
endif()

# Set C++23 standard
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_DEBUG_POSTFIX d)
set(CMAKE_RELWITHDEBINFO_POSTFIX rd)

# CMAKE_<CONFIG>_POSTFIX seeds libraries only, so without this every config of an
# executable installs over the last one.
function(rex_config_postfix target)
    set_target_properties(${target} PROPERTIES
        DEBUG_POSTFIX "${CMAKE_DEBUG_POSTFIX}"
        RELWITHDEBINFO_POSTFIX "${CMAKE_RELWITHDEBINFO_POSTFIX}")
endfunction()

if(NOT WIN32)
    # Use appropriate code model based on architecture
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64" AND NOT APPLE)
        # Large code model on Linux x86_64 for linking with very large recompiled executables (35MB+).
        # macOS uses small: the ld64 linker on macOS 15+ rejects text relocations produced
        # by -mcmodel=large, and macOS maps binaries in the low address space so ±2GB is sufficient.
        add_compile_options(-mcmodel=large)
    else()
        add_compile_options(-mcmodel=small)
    endif()
    # Position-independent code for all targets
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

# Global compile options
add_compile_options(
    -fno-strict-aliasing
    # GCC has no -ffp-model. What matters is no FP contraction: with it, GCC
    # fuses multiply-add into FMA on aarch64 and results drift from the PPC.
    $<IF:$<CXX_COMPILER_ID:GNU>,-ffp-contract=off,-ffp-model=strict>
    $<$<CONFIG:DEBUG>:-g>
    $<$<CONFIG:DEBUG>:-O0>
    $<$<CONFIG:RELEASE>:-O3>
    $<$<CONFIG:RELEASE>:-DNDEBUG>
    # rr6-nx (2026-11-11): C++ only. The block codecs (src/filesystem's rexblockcodecs: ZXC, LZ4) are the SDK's C sources,
    # and GCC warned that the option is not for C at each one.
    $<$<COMPILE_LANGUAGE:CXX>:-fno-char8_t>
)

# Platform detection (supports AMD64 and ARM64)
set(REX_TARGET_PROCESSOR "${CMAKE_SYSTEM_PROCESSOR}")
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    list(LENGTH CMAKE_OSX_ARCHITECTURES REX_OSX_ARCH_COUNT)
    if(REX_OSX_ARCH_COUNT GREATER 1)
        message(FATAL_ERROR "ReXGlue macOS presets expect a single CMAKE_OSX_ARCHITECTURES value")
    endif()
    list(GET CMAKE_OSX_ARCHITECTURES 0 REX_TARGET_PROCESSOR)
endif()

if(REXGLUE_PLATFORM_SWITCH)
    # Horizon on aarch64. Code detects it through __SWITCH__ (rex/platform.h);
    # CMAKE_SYSTEM_NAME is Generic, so neither WIN32 nor UNIX is set.
    set(REX_PLATFORM "switch-arm64")
    # Headers Horizon lacks (netinet/ip.h, endian.h), ahead of everything.
    include_directories(BEFORE SYSTEM ${CMAKE_CURRENT_SOURCE_DIR}/switch_compat)
elseif(WIN32)
    if(REX_TARGET_PROCESSOR MATCHES "AMD64|x86_64")
        set(REX_PLATFORM "win-amd64")
    elseif(REX_TARGET_PROCESSOR MATCHES "aarch64|ARM64|arm64")
        set(REX_PLATFORM "win-arm64")
    else()
        message(FATAL_ERROR "Unsupported Windows architecture: ${REX_TARGET_PROCESSOR}")
    endif()
    add_compile_definitions(REX_PLATFORM_WINDOWS=1)
elseif(UNIX AND NOT APPLE)
    if(REX_TARGET_PROCESSOR MATCHES "AMD64|x86_64")
        set(REX_PLATFORM "linux-amd64")
    elseif(REX_TARGET_PROCESSOR MATCHES "aarch64|ARM64|arm64")
        set(REX_PLATFORM "linux-arm64")
    else()
        set(REX_PLATFORM "linux-${REX_TARGET_PROCESSOR}")
    endif()
    add_compile_definitions(REX_PLATFORM_LINUX=1)
elseif(APPLE)
    if(REX_TARGET_PROCESSOR MATCHES "AMD64|x86_64")
        set(REX_PLATFORM "mac-amd64")
    elseif(REX_TARGET_PROCESSOR MATCHES "aarch64|ARM64|arm64")
        set(REX_PLATFORM "mac-arm64")
    else()
        set(REX_PLATFORM "mac-${REX_TARGET_PROCESSOR}")
    endif()
    add_compile_definitions(REX_PLATFORM_MAC=1)
else()
    message(FATAL_ERROR "Unsupported platform. ReXGlue supports Windows, Linux, and macOS only.")
endif()

# Build config as compile definition (multi-config generators don't know config at configure time)
add_compile_definitions(REXGLUE_BUILD_CONFIG="$<CONFIG>")

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/rex_pch.cmake)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/rex_version.cmake)
rex_resolve_version(REXGLUE_FULL_VERSION
    FLOOR_MAJOR ${PROJECT_VERSION_MAJOR}
    FLOOR_MINOR ${PROJECT_VERSION_MINOR})

# Strip the -id trailer (if any) for the numeric-only version.
string(REGEX REPLACE "-.*$" "" REXGLUE_NUMERIC_VERSION "${REXGLUE_FULL_VERSION}")

# Parse up to 4 numeric components for consumers that want integer access.
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)(\\.([0-9]+))?(\\.([0-9]+))?" _ "${REXGLUE_NUMERIC_VERSION}")
set(REXGLUE_DERIVED_MAJOR "${CMAKE_MATCH_1}")
set(REXGLUE_DERIVED_MINOR "${CMAKE_MATCH_2}")
if(CMAKE_MATCH_4)
    set(REXGLUE_DERIVED_PATCH "${CMAKE_MATCH_4}")
else()
    set(REXGLUE_DERIVED_PATCH "0")
endif()
if(CMAKE_MATCH_6)
    set(REXGLUE_DERIVED_TWEAK "${CMAKE_MATCH_6}")
else()
    set(REXGLUE_DERIVED_TWEAK "0")
endif()

set(REXGLUE_FLOOR_VERSION
    "${REXGLUE_DERIVED_MAJOR}.${REXGLUE_DERIVED_MINOR}.${REXGLUE_DERIVED_PATCH}")

rex_version_channel(REXGLUE_VERSION_CHANNEL VERSION "${REXGLUE_FULL_VERSION}")

# Generate version header -- must run after REX_PLATFORM is set
# Timestamp is set at configure time -- intentionally not updated on every rebuild
string(TIMESTAMP REXGLUE_BUILD_TIMESTAMP "%Y%m%d_%H%M")
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/include/rex/version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/include/rex/version.h
    @ONLY
)

# Output directories (multi-config appends /<Config>/ automatically)
# renut-ultimate (2026-11-07): REXGLUE_OUTPUT_IN_BUILD keeps them in this build folder. An app building the SDK from source
# in several folders (the everyday one, PGO's instrumented and optimised builds) otherwise has every folder write the same
# out/<platform> libraries, each replacing the others' (which kept the SDK out of the app's LTO and PGO).
option(REXGLUE_OUTPUT_IN_BUILD "The SDK's libraries and tools in this build folder, not out/<platform> of the SDK" OFF)
if(REXGLUE_OUTPUT_IN_BUILD)
    set(REXGLUE_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/out")
else()
    set(REXGLUE_OUTPUT_DIR "${REXGLUE_ROOT}/out/${REX_PLATFORM}")
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${REXGLUE_OUTPUT_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${REXGLUE_OUTPUT_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${REXGLUE_OUTPUT_DIR}")

# Sanitizer support for debugging memory corruption and undefined behavior
if(REXGLUE_ENABLE_SANITIZERS)
    message(STATUS "Enabling UndefinedBehaviorSanitizer (UBSan only - ASan conflicts with custom memory mapping)")
    # Note: ASan doesn't work well with the custom mmap at 0x100000000, so we only use UBSan
    add_compile_options(-fsanitize=undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=undefined)
endif()

if(REXGLUE_BUILD_TESTS)
    list(APPEND CMAKE_MODULE_PATH "${REXGLUE_ROOT}/cmake")
    list(APPEND CMAKE_MODULE_PATH "${REXGLUE_ROOT}/thirdparty/catch2/extras")
endif()

# Third-party dependencies (vendored sources only)
add_subdirectory(thirdparty)

# Enable warnings after thirdparty
add_compile_options(
    -Wall
    -Wextra
)

include_directories(${REXGLUE_ROOT}/include)

add_subdirectory(src/core)
add_subdirectory(src/filesystem)
add_subdirectory(src/ui)
add_subdirectory(src/input)
add_subdirectory(src/audio)
add_subdirectory(src/graphics)
add_subdirectory(src/system)
add_subdirectory(src/kernel)

# Asset-free link smoke test for the fork's actual static NVK archive.
# This is not a game and does not exercise the recompiled guest.
option(ME_NVK_LINK_PROBE "Link a small Horizon NVK verification NRO" OFF)
if(ME_NVK_LINK_PROBE)
    if(NOT REXGLUE_PLATFORM_SWITCH OR NOT REXGLUE_SWITCH_NVK)
        message(FATAL_ERROR "ME_NVK_LINK_PROBE requires Switch with NVK")
    endif()
    add_executable(me_nvk_link_probe
        "${CMAKE_CURRENT_SOURCE_DIR}/../tools/checks/me_nvk_link_probe.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/switch_elf_stubs.c")
    target_link_libraries(me_nvk_link_probe PRIVATE rex::nvk Vulkan::Headers)
    rexglue_switch_add_nro(me_nvk_link_probe
        NAME "ME NX NVK link probe" AUTHOR "Mirror's Edge NX contributors" VERSION "0.1.0")
endif()

# Asset-free physical GPU submission/readback test (execution requires hardware).
option(ME_NVK_EXECUTION_PROBE "Build a Horizon NVK GPU execution probe" OFF)
if(ME_NVK_EXECUTION_PROBE)
    if(NOT REXGLUE_PLATFORM_SWITCH OR NOT REXGLUE_SWITCH_NVK)
        message(FATAL_ERROR "ME_NVK_EXECUTION_PROBE requires Switch with NVK")
    endif()
    add_executable(me_nvk_execution_probe
        "${CMAKE_CURRENT_SOURCE_DIR}/../tools/checks/me_nvk_execution_probe.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/switch_elf_stubs.c")
    target_link_libraries(me_nvk_execution_probe PRIVATE rex::nvk Vulkan::Headers)
    rexglue_switch_add_nro(me_nvk_execution_probe
        NAME "ME NX NVK execution probe" AUTHOR "Mirror's Edge NX contributors" VERSION "0.1.0")
endif()

# Asset-free offscreen graphics draw and exact pixel readback.
option(ME_NVK_GRAPHICS_PROBE "Build an NVK graphics execution probe" OFF)
if(ME_NVK_GRAPHICS_PROBE)
    if(NOT REXGLUE_PLATFORM_SWITCH OR NOT REXGLUE_SWITCH_NVK)
        message(FATAL_ERROR "ME_NVK_GRAPHICS_PROBE requires Switch with NVK")
    endif()
    find_program(ME_PROBE_GLSLANG glslangValidator REQUIRED)
    find_program(ME_PROBE_SPIRV_VAL spirv-val REQUIRED)
    set(_probe_src "${CMAKE_CURRENT_SOURCE_DIR}/../tools/checks")
    set(_probe_gen "${CMAKE_CURRENT_BINARY_DIR}/me-probe-shaders")
    foreach(_stage vert frag)
        add_custom_command(OUTPUT "${_probe_gen}/me_probe_${_stage}.inc"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${_probe_gen}"
            COMMAND "${ME_PROBE_GLSLANG}" -V --target-env vulkan1.0 -o "${_probe_gen}/me_probe_${_stage}.spv" "${_probe_src}/me_probe.${_stage}"
            COMMAND "${ME_PROBE_SPIRV_VAL}" --target-env vulkan1.0 "${_probe_gen}/me_probe_${_stage}.spv"
            COMMAND "${ME_PROBE_GLSLANG}" -V --target-env vulkan1.0 -x -o "${_probe_gen}/me_probe_${_stage}.inc" "${_probe_src}/me_probe.${_stage}"
            DEPENDS "${_probe_src}/me_probe.${_stage}" VERBATIM)
    endforeach()
    add_executable(me_nvk_graphics_probe "${_probe_src}/me_nvk_graphics_probe.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/switch_elf_stubs.c"
        "${_probe_gen}/me_probe_vert.inc" "${_probe_gen}/me_probe_frag.inc")
    target_include_directories(me_nvk_graphics_probe PRIVATE "${_probe_gen}")
    target_link_libraries(me_nvk_graphics_probe PRIVATE rex::nvk Vulkan::Headers)
    rexglue_switch_add_nro(me_nvk_graphics_probe
        NAME "ME NX NVK graphics probe" AUTHOR "Mirror's Edge NX contributors" VERSION "0.1.0")
endif()

# The production PM4 run helper on real Cortex-A57 NEON, not SIMDe.
option(ME_PM4_NATIVE_PROBE "Build native PM4 differential test NRO" OFF)
if(ME_PM4_NATIVE_PROBE)
    if(NOT REXGLUE_PLATFORM_SWITCH)
        message(FATAL_ERROR "ME_PM4_NATIVE_PROBE requires Switch")
    endif()
    add_executable(me_pm4_native_probe
        "${CMAKE_CURRENT_SOURCE_DIR}/../tools/checks/me_pm4_runs_test.cpp")
    target_include_directories(me_pm4_native_probe PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/../app/src/me")
    target_compile_features(me_pm4_native_probe PRIVATE cxx_std_23)
    target_compile_options(me_pm4_native_probe PRIVATE -O2 -mearly-ra=none -mno-outline-atomics)
    target_link_libraries(me_pm4_native_probe PRIVATE nx m)
    rexglue_switch_add_nro(me_pm4_native_probe
        NAME "ME NX native PM4 probe" AUTHOR "Mirror's Edge NX contributors" VERSION "0.1.0")
endif()

# Exercise the same whole-archive runtime, Xenos plugin and startup objects
# as a game consumer, without generated code or a guest executable.
option(ME_RUNTIME_LINK_PROBE "Link a full Horizon SDK consumer verification NRO" OFF)
if(ME_RUNTIME_LINK_PROBE)
    if(NOT REXGLUE_PLATFORM_SWITCH OR NOT REXGLUE_SWITCH_NVK)
        message(FATAL_ERROR "ME_RUNTIME_LINK_PROBE requires Switch with NVK")
    endif()
    set(REXGLUE_SHARE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/ui")
    add_executable(me_runtime_link_probe
        "${CMAKE_CURRENT_SOURCE_DIR}/../tools/checks/me_runtime_link_probe.cpp")
    rexglue_configure_target(me_runtime_link_probe GPU_PLUGINS xenos)
    target_link_options(me_runtime_link_probe PRIVATE
        "LINKER:-Map=${CMAKE_CURRENT_BINARY_DIR}/me_runtime_link_probe.map")
    rexglue_switch_add_nro(me_runtime_link_probe
        NAME "ME NX runtime link probe" AUTHOR "Mirror's Edge NX contributors" VERSION "0.1.0")
endif()

if(NOT REXGLUE_PLATFORM_SWITCH)
    # Host tools. Code generation runs on the PC; a Switch build compiles its
    # output.
    add_subdirectory(src/codegen)
    add_subdirectory(src/rexglue)
endif()

# Add tests subdirectory if tests are enabled
if(REXGLUE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(cmake/rexglue_link_audit.cmake)

# Print configuration summary
message(STATUS "===========================================")
message(STATUS "ReXGlue Configuration Summary:")
message(STATUS "  Version: ${REXGLUE_FULL_VERSION} (${REXGLUE_VERSION_CHANNEL})")
message(STATUS "  Platform: ${REX_PLATFORM}")
message(STATUS "  Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  Configurations: ${CMAKE_CONFIGURATION_TYPES}")
message(STATUS "  Output Dir: ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
message(STATUS "  C++ Standard: C++${CMAKE_CXX_STANDARD}")
message(STATUS "  Graphics: D3D12=${REXGLUE_USE_D3D12} Vulkan=${REXGLUE_USE_VULKAN}")
message(STATUS "  FidelityFX: ${REXGLUE_ENABLE_FIDELITYFX}")
message(STATUS "  Tracy: ${REXGLUE_ENABLE_TRACY}")
message(STATUS "  Perf Counters: ${REXGLUE_ENABLE_PERF_COUNTERS}")
message(STATUS "===========================================")

# Host-only SDK install/export rules. The Horizon build has no host CLI
# or rexcodegen target, and uses a static runtime directly from the source tree.
if(PROJECT_IS_TOP_LEVEL AND NOT REXGLUE_PLATFORM_SWITCH)
    include(cmake/rexglue_devenv.cmake)
    include(cmake/rexglue_install.cmake)
elseif(NOT PROJECT_IS_TOP_LEVEL)
    # When consumed via add_subdirectory(), provide the same interface as find_package().
    # This sets REXGLUE_SHARE_DIR and makes rexglue_configure_target() available.
    set(REXGLUE_SHARE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/ui" PARENT_SCOPE)
    set(REXGLUE_SHARE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/ui")
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/rexglue_helpers.cmake)
endif()
