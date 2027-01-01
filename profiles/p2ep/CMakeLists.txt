set(P2EP_PROFILE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(P2_COMMON_DIR "${PROJECT_SOURCE_DIR}/profiles/p2_common")

set(P2EP_GENERATED_DIR "${P2EP_PROFILE_DIR}/generated" CACHE PATH "Eternal Punishment generated code directory")
option(P2EP_OPTIMIZE_QUICK_BUILD
    "Compile Eternal Punishment generated units at -O1 instead of -O0 in quick builds to prevent 16-26 FPS slowdowns" ON)
file(GLOB P2EP_GENERATED CONFIGURE_DEPENDS "${P2EP_GENERATED_DIR}/*.cpp")
if(P2EP_GENERATED)
    list(LENGTH P2EP_GENERATED P2EP_GENERATED_COUNT)
    message(STATUS "p2ep: ${P2EP_GENERATED_COUNT} generated AOT units")
    if(MSVC)
        set(P2EP_GENERATED_OPTIONS "/O${PSPRECOMP_GENERATED_OPT_LEVEL};/Ob0;/bigobj")
    elseif(PSPRECOMP_GENERATED_OPT_LEVEL STREQUAL "0" AND P2EP_OPTIMIZE_QUICK_BUILD)
        # Unlike Innocent Sin, Eternal Punishment lacks a profiled hot-unit list, so -O0 leaves
        # 100% of guest code unoptimized (~3-5x slower on Windows/Linux quick builds).
        message(STATUS "p2ep: promoting generated units from -O0 to -O1 (set P2EP_OPTIMIZE_QUICK_BUILD=OFF to override)")
        set(P2EP_GENERATED_OPTIONS "-O1;-g0")
    else()
        set(P2EP_GENERATED_OPTIONS "-O${PSPRECOMP_GENERATED_OPT_LEVEL};-g0")
    endif()
    set_source_files_properties(${P2EP_GENERATED} PROPERTIES COMPILE_OPTIONS "${P2EP_GENERATED_OPTIONS}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${P2EP_GENERATED})
else()
    message(STATUS "p2ep: no generated AOT units yet; linking stub (run profiles/p2ep/scripts/generate.ps1 once EBOOT.ELF is ready)")
    set(P2EP_GENERATED host/generated_stub.cpp)
endif()

set(P2_CODE_MOD_SOURCES "")
set(P2_CODE_MOD_INCLUDE_DIRS "")
set(P2_CODE_MOD_DEFINES "")
if(EXISTS "${P2EP_GENERATED_DIR}/p2_mods_manifest.cmake")
    include("${P2EP_GENERATED_DIR}/p2_mods_manifest.cmake")
    message(STATUS "p2ep: loaded build-time code mod manifest")
endif()

add_library(p2ep_generated OBJECT ${P2EP_GENERATED})
target_include_directories(p2ep_generated PRIVATE
    "${PROJECT_SOURCE_DIR}/include"
    "${P2EP_GENERATED_DIR}"
    ${P2_CODE_MOD_INCLUDE_DIRS})
if(P2_CODE_MOD_DEFINES)
    target_compile_definitions(p2ep_generated PRIVATE ${P2_CODE_MOD_DEFINES})
endif()
set_target_properties(p2ep_generated PROPERTIES JOB_POOL_COMPILE psprecomp_generated)

option(P2EP_RENDERER "Enable SDL3 + Vulkan renderer checks" ON)
if(P2EP_RENDERER)
    find_package(SDL3 QUIET)
    find_package(Vulkan QUIET)
    find_program(P2EP_GLSLANG NAMES glslangValidator glslang)
    if(SDL3_FOUND AND Vulkan_FOUND AND P2EP_GLSLANG)
        message(STATUS "p2ep: SDL3 + Vulkan + glslang detected (ready for renderer integration)")
    else()
        message(STATUS "p2ep: building headless bootstrap (SDL3=${SDL3_FOUND}, Vulkan=${Vulkan_FOUND}, glslang=${P2EP_GLSLANG})")
    endif()
endif()

include("${P2_COMMON_DIR}/cmake/p2_host.cmake")

set(P2EP_HOST_SOURCES host/main.cpp $<TARGET_OBJECTS:p2ep_generated> ${P2_CODE_MOD_SOURCES})
if(WIN32 AND EXISTS "${P2EP_PROFILE_DIR}/host/p2ep.rc")
    list(APPEND P2EP_HOST_SOURCES host/p2ep.rc)
endif()

p2_add_game_target(Yakumo p2ep p2ep_generated ${P2EP_HOST_SOURCES})
p2_configure_host_target(Yakumo)
target_include_directories(Yakumo PRIVATE
    "${P2EP_PROFILE_DIR}/host"
    ${P2_CODE_MOD_INCLUDE_DIRS})
if(P2_CODE_MOD_DEFINES)
    target_compile_definitions(Yakumo PRIVATE ${P2_CODE_MOD_DEFINES})
endif()
target_link_libraries(Yakumo PRIVATE psprecomp_core)
set_target_properties(Yakumo PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    ENABLE_EXPORTS TRUE
    WINDOWS_EXPORT_ALL_SYMBOLS TRUE)

if(PSPRECOMP_BUILD_TESTS AND PSPRECOMP_BUILD_PROFILE_TESTS AND NOT P2_ANDROID_APP)
    add_test(NAME p2ep_bootstrap_smoke COMMAND Yakumo --smoke)
endif()
