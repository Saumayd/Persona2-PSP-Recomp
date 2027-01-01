set(P2IS_PROFILE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(P2_COMMON_DIR "${PROJECT_SOURCE_DIR}/profiles/p2_common")

set(P2IS_GENERATED_DIR "${P2IS_PROFILE_DIR}/generated" CACHE PATH "Innocent Sin generated code directory")
if(ANDROID)
    option(P2IS_ANDROID_HOT_CODE_OPT
        "Optimize known Innocent Sin hot units when using the Android quick build" ON)
endif()
if(WIN32 AND NOT MSVC)
    option(P2IS_WINDOWS_HOT_CODE_OPT
        "Optimize frequently executed Innocent Sin units in Windows quick builds" ON)
endif()
file(GLOB P2IS_GENERATED CONFIGURE_DEPENDS "${P2IS_GENERATED_DIR}/*.cpp")
if(P2IS_GENERATED)
    list(LENGTH P2IS_GENERATED P2IS_GENERATED_COUNT)
    message(STATUS "p2is: ${P2IS_GENERATED_COUNT} generated AOT units")
    if(MSVC)
        if(PSPRECOMP_GENERATED_OPT_LEVEL STREQUAL "g")
            set(P2IS_GENERATED_OPTIONS "/O1;/Ob0;/bigobj")
        else()
            set(P2IS_GENERATED_OPTIONS "/O${PSPRECOMP_GENERATED_OPT_LEVEL};/Ob0;/bigobj")
        endif()
    else()
        set(P2IS_GENERATED_OPTIONS "-O${PSPRECOMP_GENERATED_OPT_LEVEL};-g0")
    endif()
    set_source_files_properties(${P2IS_GENERATED} PROPERTIES COMPILE_OPTIONS "${P2IS_GENERATED_OPTIONS}")
    set(_p2is_hot_units "")
    if(WIN32 AND NOT MSVC AND PSPRECOMP_GENERATED_OPT_LEVEL STREQUAL "0" AND P2IS_WINDOWS_HOT_CODE_OPT)
        # Profiled in the first story scene and at Seven Sisters High on the US build.
        # These units dominate guest time even when the renderer is idle.
        set(_p2is_hot_units
            0001 0002 0003 0024 0049 0050 0051 0057 0094 0095 0097
            0102 0103 0105 0136 0142 0202 0203 0207 0209 0210 0212)
    elseif(NOT MSVC AND (NOT PSPRECOMP_GENERATED_OPT_LEVEL STREQUAL "0" OR
           (ANDROID AND P2_ANDROID_APP AND P2IS_ANDROID_HOT_CODE_OPT)))
        set(_p2is_hot_units
            0000 0001 0002 0003 0004 0005 0006 0007 0008 0009 0010 0011
            0018 0024 0049 0050 0051 0106 0108 0136 0139 0142 0202 0207 0209 0210)
        if(ANDROID AND P2_ANDROID_APP)
            list(APPEND _p2is_hot_units 0212)
        endif()
    endif()
    if(_p2is_hot_units)
        foreach(_hot_unit IN LISTS _p2is_hot_units)
            set(_hot_file "${P2IS_GENERATED_DIR}/generated_unit_${_hot_unit}.cpp")
            if(EXISTS "${_hot_file}")
                set_source_files_properties("${_hot_file}" PROPERTIES COMPILE_OPTIONS "-O2;-g0")
            endif()
        endforeach()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${P2IS_GENERATED})
else()
    message(STATUS "p2is: no generated AOT units yet; linking stub (run profiles/p2is/scripts/generate.ps1 once EBOOT.ELF is ready)")
    set(P2IS_GENERATED host/generated_stub.cpp)
endif()

set(P2_CODE_MOD_SOURCES "")
set(P2_CODE_MOD_INCLUDE_DIRS "")
set(P2_CODE_MOD_DEFINES "")
if(EXISTS "${P2IS_GENERATED_DIR}/p2_mods_manifest.cmake")
    include("${P2IS_GENERATED_DIR}/p2_mods_manifest.cmake")
    message(STATUS "p2is: loaded build-time code mod manifest")
endif()

add_library(p2is_generated OBJECT ${P2IS_GENERATED})
target_include_directories(p2is_generated PRIVATE
    "${PROJECT_SOURCE_DIR}/include"
    "${P2IS_GENERATED_DIR}"
    ${P2_CODE_MOD_INCLUDE_DIRS})
if(P2_CODE_MOD_DEFINES)
    target_compile_definitions(p2is_generated PRIVATE ${P2_CODE_MOD_DEFINES})
endif()
set_target_properties(p2is_generated PROPERTIES JOB_POOL_COMPILE psprecomp_generated)

option(P2IS_RENDERER "Enable SDL3 + Vulkan renderer checks" ON)
if(P2IS_RENDERER)
    find_package(SDL3 QUIET)
    find_package(Vulkan QUIET)
    find_program(P2IS_GLSLANG NAMES glslangValidator glslang)
    if(SDL3_FOUND AND Vulkan_FOUND AND P2IS_GLSLANG)
        message(STATUS "p2is: SDL3 + Vulkan + glslang detected (ready for renderer integration)")
    else()
        message(STATUS "p2is: building headless bootstrap (SDL3=${SDL3_FOUND}, Vulkan=${Vulkan_FOUND}, glslang=${P2IS_GLSLANG})")
    endif()
endif()

include("${P2_COMMON_DIR}/cmake/p2_host.cmake")

set(P2IS_HOST_SOURCES host/main.cpp $<TARGET_OBJECTS:p2is_generated> ${P2_CODE_MOD_SOURCES})
if(WIN32 AND EXISTS "${P2IS_PROFILE_DIR}/host/p2is.rc")
    list(APPEND P2IS_HOST_SOURCES host/p2is.rc)
endif()

p2_add_game_target(Yakumo p2is p2is_generated ${P2IS_HOST_SOURCES})
p2_configure_host_target(Yakumo)
target_include_directories(Yakumo PRIVATE
    "${P2IS_PROFILE_DIR}/host"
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
    add_test(NAME p2is_bootstrap_smoke COMMAND Yakumo --smoke)
endif()
