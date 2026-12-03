set(P1_PROFILE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(P2_COMMON_DIR "${PROJECT_SOURCE_DIR}/profiles/p2_common")

file(GLOB P1_GENERATED CONFIGURE_DEPENDS "${P1_PROFILE_DIR}/generated/*.cpp")
if(P1_GENERATED)
    list(LENGTH P1_GENERATED P1_GENERATED_COUNT)
    message(STATUS "p1: ${P1_GENERATED_COUNT} generated AOT units")
    if(MSVC)
        set(P1_GENERATED_OPTIONS "/O${PSPRECOMP_GENERATED_OPT_LEVEL};/Ob0;/bigobj")
    else()
        set(P1_GENERATED_OPTIONS "-O${PSPRECOMP_GENERATED_OPT_LEVEL};-g0")
    endif()
    set_source_files_properties(${P1_GENERATED} PROPERTIES COMPILE_OPTIONS "${P1_GENERATED_OPTIONS}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${P1_GENERATED})
else()
    message(STATUS "p1: no generated AOT units yet; linking stub (AOT generation for p1 is not wired up yet)")
    set(P1_GENERATED host/generated_stub.cpp)
endif()

add_library(p1_generated OBJECT ${P1_GENERATED})
target_include_directories(p1_generated PRIVATE
    "${PROJECT_SOURCE_DIR}/include"
    "${P1_PROFILE_DIR}/generated")
set_target_properties(p1_generated PROPERTIES JOB_POOL_COMPILE psprecomp_generated)

option(P1_RENDERER "Enable SDL3 + Vulkan renderer checks" ON)
if(P1_RENDERER)
    find_package(SDL3 QUIET)
    find_package(Vulkan QUIET)
    find_program(P1_GLSLANG NAMES glslangValidator glslang)
    if(SDL3_FOUND AND Vulkan_FOUND AND P1_GLSLANG)
        message(STATUS "p1: SDL3 + Vulkan + glslang detected (ready for renderer integration)")
    else()
        message(STATUS "p1: building headless bootstrap (SDL3=${SDL3_FOUND}, Vulkan=${Vulkan_FOUND}, glslang=${P1_GLSLANG})")
    endif()
endif()

include("${P2_COMMON_DIR}/cmake/p2_host.cmake")

set(P1_HOST_SOURCES host/main.cpp $<TARGET_OBJECTS:p1_generated>)
if(WIN32 AND EXISTS "${P1_PROFILE_DIR}/host/p1.rc")
    list(APPEND P1_HOST_SOURCES host/p1.rc)
endif()

add_executable(Yakumo ${P1_HOST_SOURCES})
p2_configure_host_target(Yakumo)
target_include_directories(Yakumo PRIVATE
    "${P1_PROFILE_DIR}/host")
target_link_libraries(Yakumo PRIVATE psprecomp_core)
set_target_properties(Yakumo PROPERTIES
    OUTPUT_NAME p1
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    ENABLE_EXPORTS TRUE
    WINDOWS_EXPORT_ALL_SYMBOLS TRUE)

if(PSPRECOMP_BUILD_TESTS AND PSPRECOMP_BUILD_PROFILE_TESTS)
    add_test(NAME p1_bootstrap_smoke COMMAND Yakumo --smoke)
    set_tests_properties(p1_bootstrap_smoke PROPERTIES PASS_REGULAR_EXPRESSION
        "Profile: p1 \\(Shin Megami Tensei: Persona\\).*Disc ID: ULUS-10432.*Bootstrap smoke OK")
    add_executable(p1_frame_pacing_tests tests/frame_pacing_tests.cpp)
    target_include_directories(p1_frame_pacing_tests PRIVATE "${P2_COMMON_DIR}/host")
    add_test(NAME p1_frame_pacing_tests COMMAND p1_frame_pacing_tests)
    # Needs the user's own dump and generated code, so it only exists on machines that have them.
    if(P1_GENERATED AND EXISTS "${P1_PROFILE_DIR}/game/EBOOT.ELF")
        add_test(NAME p1_hle_imports_covered COMMAND Yakumo "${P1_PROFILE_DIR}/game")
        set_tests_properties(p1_hle_imports_covered PROPERTIES
            ENVIRONMENT "P2_HEADLESS=1;P2_MUTE=1;P2_NO_CONFIG_SAVE=1;P2_STUB_TRACE=1;P2_MAX_DISPATCHES=2000000"
            PASS_REGULAR_EXPRESSION "HLE imports: 193 total, [0-9]+ registered, 0 trace stubs"
            TIMEOUT 60)
    endif()
endif()
