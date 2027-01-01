set(P2_COMMON_HOST_DIR "${PROJECT_SOURCE_DIR}/profiles/p2_common/host")
set(P2_PSP_SAVE_DIR "${PROJECT_SOURCE_DIR}/profiles/mhp3rd/host")
set(P2_PSP_SAVE_DEPS "${PROJECT_SOURCE_DIR}/profiles/mhp3rd/third_party")
set(P2_PSP_SAVE_SOURCES
    "${P2_PSP_SAVE_DIR}/save_data/aes128.cpp"
    "${P2_PSP_SAVE_DIR}/save_data/param_sfo.cpp"
    "${P2_PSP_SAVE_DIR}/save_data/savedata_crypto.cpp"
    "${P2_PSP_SAVE_DIR}/save_data/savedata_store.cpp"
    "${P2_PSP_SAVE_DIR}/platform/utf8_path.cpp"
    "${P2_PSP_SAVE_DEPS}/tiny_aes/aes.c")
set_source_files_properties("${P2_PSP_SAVE_DEPS}/tiny_aes/aes.c" PROPERTIES LANGUAGE CXX)
option(P2_COPY_WINDOWS_RUNTIME_DEPS "Stage MinGW runtime DLLs beside the Windows game executable" ON)
# Optional standalone FFmpeg prefix (include/, lib/, bin/), e.g. a portable "win64-gpl-shared" build.
# Falls back to the FFMPEG_ROOT environment variable, then to the compiler prefix and MSYS2 UCRT64.
set(P2_FFMPEG_ROOT "$ENV{FFMPEG_ROOT}" CACHE PATH "Optional FFmpeg prefix used for ATRAC3/ATRAC3+ decoding")

if(PSPRECOMP_BUILD_TESTS AND PSPRECOMP_BUILD_PROFILE_TESTS)
    add_executable(p2_display_schedule_tests "${P2_COMMON_HOST_DIR}/../tests/display_schedule_tests.cpp")
    target_include_directories(p2_display_schedule_tests PRIVATE "${P2_COMMON_HOST_DIR}")
    add_test(NAME p2_display_schedule_tests COMMAND p2_display_schedule_tests)
    add_executable(p2_cheats_tests
        "${P2_COMMON_HOST_DIR}/../tests/cheats_tests.cpp"
        "${P2_COMMON_HOST_DIR}/p2_cheats.cpp")
    target_include_directories(p2_cheats_tests PRIVATE "${P2_COMMON_HOST_DIR}")
    target_link_libraries(p2_cheats_tests PRIVATE psprecomp_core)
    add_test(NAME p2_cheats_tests COMMAND p2_cheats_tests)
    add_executable(p2_texture_pack_tests
        "${P2_COMMON_HOST_DIR}/../tests/texture_pack_tests.cpp"
        "${P2_COMMON_HOST_DIR}/p2_texture_pack.cpp"
        "${P2_COMMON_HOST_DIR}/p2_ge_state.cpp")
    target_include_directories(p2_texture_pack_tests PRIVATE "${P2_COMMON_HOST_DIR}")
    target_link_libraries(p2_texture_pack_tests PRIVATE psprecomp_core)
    if(WIN32)
        target_link_libraries(p2_texture_pack_tests PRIVATE windowscodecs ole32)
    endif()
    add_test(NAME p2_texture_pack_tests COMMAND p2_texture_pack_tests)
    add_executable(p2_render_tests
        "${P2_COMMON_HOST_DIR}/../tests/render_tests.cpp"
        "${P2_COMMON_HOST_DIR}/p2_texture_decode.cpp"
        "${P2_COMMON_HOST_DIR}/p2_xbrz.cpp"
        "${P2_COMMON_HOST_DIR}/p2_postprocess.cpp")
    target_include_directories(p2_render_tests PRIVATE "${P2_COMMON_HOST_DIR}")
    target_link_libraries(p2_render_tests PRIVATE psprecomp_core)
    add_test(NAME p2_render_tests COMMAND p2_render_tests)
    add_executable(p2_savestate_tests
        "${P2_COMMON_HOST_DIR}/../tests/savestate_tests.cpp"
        "${P2_COMMON_HOST_DIR}/p2_savestate.cpp"
        "${P2_COMMON_HOST_DIR}/p2_kernel.cpp"
        "${P2_COMMON_HOST_DIR}/p2_ge_state.cpp"
        "${P2_COMMON_HOST_DIR}/p2_sas_core.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_io.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_media.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_utility.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_audio_codecs.cpp"
        "${P2_COMMON_HOST_DIR}/p2_iso.cpp"
        ${P2_PSP_SAVE_SOURCES})
    target_include_directories(p2_savestate_tests PRIVATE
        "${P2_COMMON_HOST_DIR}" "${P2_PSP_SAVE_DIR}" "${P2_PSP_SAVE_DEPS}")
    target_link_libraries(p2_savestate_tests PRIVATE psprecomp_core)
    add_test(NAME p2_savestate_tests COMMAND p2_savestate_tests)
    add_executable(p2_psp_save_tests
        "${P2_COMMON_HOST_DIR}/../tests/psp_save_tests.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_utility.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle.cpp"
        "${P2_COMMON_HOST_DIR}/p2_kernel.cpp"
        "${P2_COMMON_HOST_DIR}/p2_iso.cpp"
        ${P2_PSP_SAVE_SOURCES})
    target_include_directories(p2_psp_save_tests PRIVATE
        "${P2_COMMON_HOST_DIR}" "${P2_PSP_SAVE_DIR}" "${P2_PSP_SAVE_DEPS}")
    target_link_libraries(p2_psp_save_tests PRIVATE psprecomp_core)
    add_test(NAME p2_psp_save_tests COMMAND p2_psp_save_tests)
endif()

set(P2_ANDROID_FFMPEG_ROOT "" CACHE PATH "Android FFmpeg SDK prefix")
option(P2_ANDROID_APP "Build the Persona 2 SDLActivity native library" OFF)

if(P2_ANDROID_APP AND CMAKE_BUILD_TYPE STREQUAL "Release" AND PSPRECOMP_GENERATED_OPT_LEVEL STREQUAL "0")
    message(WARNING
        "Android Release is using -O0 for some or all generated PSP code. "
        "Use -DPSPRECOMP_GENERATED_OPT_LEVEL=2 for full optimization.")
endif()

function(p2_add_game_target target_name profile generated_target)
    if(P2_ANDROID_APP)
        if(NOT ANDROID)
            message(FATAL_ERROR "P2_ANDROID_APP requires an Android NDK toolchain")
        endif()
        find_package(SDL3 CONFIG REQUIRED)
        add_library(${target_name} SHARED ${ARGN})
        set_target_properties(${target_name} PROPERTIES OUTPUT_NAME main
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        set_target_properties(psprecomp_core ${generated_target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
        target_compile_definitions(${target_name} PRIVATE P2_ANDROID_APP=1)
    else()
        add_executable(${target_name} ${ARGN})
        set_target_properties(${target_name} PROPERTIES OUTPUT_NAME ${profile})
    endif()
endfunction()

option(P2_REQUIRE_DESKTOP_MEDIA "Require SDL3, FFmpeg and Vulkan shader tools for a playable desktop build" OFF)

function(p2_configure_host_target target_name)
    if(MINGW AND CMAKE_RC_COMPILER MATCHES "windres(\\.exe)?$" AND CMAKE_RC_COMPILER MATCHES " ")
        # windres passes the absolute GCC path through cmd.exe, which strips
        # its quotes when the command also has quoted includes. Setup puts
        # the bundled bin directory first on PATH. Keep windres' default flags.
        set(CMAKE_RC_FLAGS
            "${CMAKE_RC_FLAGS} --preprocessor=gcc --preprocessor-arg=-E --preprocessor-arg=-xc --preprocessor-arg=-DRC_INVOKED"
            PARENT_SCOPE)
    endif()

    target_sources(${target_name} PRIVATE
        "${P2_COMMON_HOST_DIR}/p2_bootstrap.cpp"
        "${P2_COMMON_HOST_DIR}/p2_cheats.cpp"
        "${P2_COMMON_HOST_DIR}/p2_savestate.cpp"
        "${P2_COMMON_HOST_DIR}/p2_kernel.cpp"
        "${P2_COMMON_HOST_DIR}/p2_iso.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_sysmem.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_threadman.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_system.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_io.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_media.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_utility.cpp"
        "${P2_COMMON_HOST_DIR}/p2_hle_audio_codecs.cpp"
        "${P2_COMMON_HOST_DIR}/p2_sas_core.cpp"
        "${P2_COMMON_HOST_DIR}/p2_ge_state.cpp"
        "${P2_COMMON_HOST_DIR}/p2_texture_decode.cpp"
        "${P2_COMMON_HOST_DIR}/p2_texture_pack.cpp"
        "${P2_COMMON_HOST_DIR}/p2_prompt_glyphs.cpp"
        "${P2_COMMON_HOST_DIR}/p2_xbrz.cpp"
        "${P2_COMMON_HOST_DIR}/p2_soft_gpu.cpp"
        "${P2_COMMON_HOST_DIR}/p2_d3d11_gpu.cpp"
        "${P2_COMMON_HOST_DIR}/p2_sdl_gpu.cpp"
        "${P2_COMMON_HOST_DIR}/p2_postprocess.cpp"
        "${P2_COMMON_HOST_DIR}/p2_discord_rpc.cpp"
        "${P2_COMMON_HOST_DIR}/p2_input.cpp"
        "${P2_COMMON_HOST_DIR}/p2_sdl_host.cpp")
    target_sources(${target_name} PRIVATE ${P2_PSP_SAVE_SOURCES})
    target_include_directories(${target_name} PRIVATE "${P2_COMMON_HOST_DIR}" "${P2_PSP_SAVE_DIR}" "${P2_PSP_SAVE_DEPS}")
    target_compile_definitions(${target_name} PRIVATE
        P2_DEFAULT_NIDS_CSV="${PROJECT_SOURCE_DIR}/configs/nids.csv")

    if(WIN32)
        # Launch as a native Windows GUI app so Explorer double-clicks never pop a CMD window.
        set_target_properties(${target_name} PROPERTIES WIN32_EXECUTABLE TRUE)
        target_link_libraries(${target_name} PRIVATE d3d11 dxgi d3dcompiler_47 windowscodecs ole32)
        if(MSVC)
            target_link_options(${target_name} PRIVATE "/STACK:67108864" "/ENTRY:mainCRTStartup")
        else()
            target_link_options(${target_name} PRIVATE "-Wl,--stack,67108864")
            if(MINGW)
                # Keep Windows executables standalone outside MSYS2 shells.
                target_link_options(${target_name} PRIVATE
                    "-static-libgcc"
                    "-static-libstdc++")
                get_filename_component(_p2_mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
                if(EXISTS "${_p2_mingw_bin}/libwinpthread-1.dll")
                    add_custom_command(TARGET ${target_name} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                            "${_p2_mingw_bin}/libwinpthread-1.dll"
                            $<TARGET_FILE_DIR:${target_name}>
                        COMMENT "Copying libwinpthread-1.dll next to ${target_name}")
                endif()
            endif()
        endif()
    endif()

    if(P2_ANDROID_APP AND P2_ANDROID_FFMPEG_ROOT)
        set(_p2_ffmpeg "${P2_ANDROID_FFMPEG_ROOT}")
        foreach(file include/libavcodec/avcodec.h lib/libavcodec.so lib/libavutil.so)
            if(NOT EXISTS "${_p2_ffmpeg}/${file}")
                message(FATAL_ERROR "Missing Android FFmpeg file: ${_p2_ffmpeg}/${file}")
            endif()
        endforeach()
        target_include_directories(${target_name} SYSTEM PRIVATE "${_p2_ffmpeg}/include")
        target_link_libraries(${target_name} PRIVATE "${_p2_ffmpeg}/lib/libavcodec.so" "${_p2_ffmpeg}/lib/libavutil.so")
        target_compile_definitions(${target_name} PRIVATE P2_HAS_FFMPEG=1)
    elseif(NOT ANDROID)
        set(_p2_ffmpeg_hints)
        if(P2_FFMPEG_ROOT)
            list(APPEND _p2_ffmpeg_hints "${P2_FFMPEG_ROOT}")
        endif()
        if(_p2_mingw_bin)
            list(APPEND _p2_ffmpeg_hints "${_p2_mingw_bin}/..")
        endif()
        list(APPEND _p2_ffmpeg_hints "C:/msys64/ucrt64")
        find_path(P2_FFMPEG_INCLUDE_DIR NAMES libavcodec/avcodec.h HINTS ${_p2_ffmpeg_hints} PATH_SUFFIXES include)
        find_library(P2_AVCODEC_LIB NAMES avcodec HINTS ${_p2_ffmpeg_hints} PATH_SUFFIXES lib)
        find_library(P2_AVUTIL_LIB NAMES avutil HINTS ${_p2_ffmpeg_hints} PATH_SUFFIXES lib)
        if(P2_FFMPEG_INCLUDE_DIR AND P2_AVCODEC_LIB AND P2_AVUTIL_LIB)
            target_include_directories(${target_name} PRIVATE "${P2_FFMPEG_INCLUDE_DIR}")
            target_link_libraries(${target_name} PRIVATE "${P2_AVCODEC_LIB}" "${P2_AVUTIL_LIB}")
            target_compile_definitions(${target_name} PRIVATE P2_HAS_FFMPEG=1)
            message(STATUS "${target_name}: FFmpeg ATRAC3/ATRAC3+ decoding enabled (${P2_AVCODEC_LIB})")
        elseif(P2_REQUIRE_DESKTOP_MEDIA)
            message(FATAL_ERROR "Install the FFmpeg libavcodec and libavutil development packages.")
        endif()
    endif()

    if(P2_REQUIRE_DESKTOP_MEDIA)
        find_package(SDL3 CONFIG REQUIRED)
        find_program(P2_GLSLANG_VALIDATOR NAMES glslangValidator REQUIRED)
    else()
        find_package(SDL3 QUIET)
    endif()
    if(SDL3_FOUND AND (NOT ANDROID OR P2_ANDROID_APP))
        target_link_libraries(${target_name} PRIVATE SDL3::SDL3)
        target_compile_definitions(${target_name} PRIVATE P2_HAS_SDL3=1)
        find_program(P2_GLSLANG_VALIDATOR NAMES glslangValidator HINTS "${_p2_mingw_bin}" "C:/msys64/ucrt64/bin")
        if(P2_GLSLANG_VALIDATOR)
            if(WIN32)
                find_program(P2_SPIRV_CROSS NAMES spirv-cross HINTS "${_p2_mingw_bin}")
                find_program(P2_DXC NAMES dxc)
            endif()
            set(_p2_spv_dir "${CMAKE_CURRENT_BINARY_DIR}/generated_shaders/${target_name}")
            file(MAKE_DIRECTORY "${_p2_spv_dir}")
            set(_p2_spv_headers)
            foreach(_pair
                "p2_ge.vert|p2_ge_vert_spv.hpp|kGeVertSpv"
                "p2_ge.frag|p2_ge_frag_spv.hpp|kGeFragSpv"
                "p2_post.vert|p2_post_vert_spv.hpp|kPostVertSpv"
                "p2_post.frag|p2_post_frag_spv.hpp|kPostFragSpv"
                "p2_flow.comp|p2_flow_comp_spv.hpp|kFlowCompSpv"
                "p2_ui.vert|p2_ui_vert_spv.hpp|kUiVertSpv"
                "p2_ui.frag|p2_ui_frag_spv.hpp|kUiFragSpv")
                string(REPLACE "|" ";" _parts "${_pair}")
                list(GET _parts 0 _src_name)
                list(GET _parts 1 _hdr_name)
                list(GET _parts 2 _var_name)
                set(_src_path "${PROJECT_SOURCE_DIR}/profiles/p2_common/shaders/${_src_name}")
                set(_hdr_path "${_p2_spv_dir}/${_hdr_name}")
                add_custom_command(
                    OUTPUT "${_hdr_path}"
                    COMMAND "${P2_GLSLANG_VALIDATOR}" -V "${_src_path}" --vn "${_var_name}" -o "${_hdr_path}"
                    DEPENDS "${_src_path}"
                    COMMENT "Compiling SPIR-V shader ${_src_name} for ${target_name}")
                list(APPEND _p2_spv_headers "${_hdr_path}")
                # Single-source D3D11 HLSL generation via spirv-cross (eliminates hand-duplicated shaders).
                if(WIN32 AND P2_SPIRV_CROSS AND (_src_name STREQUAL "p2_post.frag" OR _src_name STREQUAL "p2_flow.comp"))
                    string(REGEX REPLACE "_spv\\.hpp$" "" _d3d_base "${_hdr_name}")
                    set(_d3d_spv "${_p2_spv_dir}/${_d3d_base}_d3d11.spv")
                    set(_d3d_hlsl "${_p2_spv_dir}/${_d3d_base}_d3d11.hlsl")
                    set(_d3d_hdr "${_p2_spv_dir}/${_d3d_base}_hlsl.hpp")
                    if(_src_name STREQUAL "p2_flow.comp")
                        set(_sm 50)
                        set(_hlsl_var "kFlowCompHlsl")
                    else()
                        set(_sm 40)
                        set(_hlsl_var "kPostFragHlsl")
                    endif()
                    add_custom_command(
                        OUTPUT "${_d3d_hdr}"
                        BYPRODUCTS "${_d3d_spv}" "${_d3d_hlsl}"
                        COMMAND "${P2_GLSLANG_VALIDATOR}" -V "${_src_path}" -o "${_d3d_spv}"
                        COMMAND "${P2_SPIRV_CROSS}" "${_d3d_spv}" --hlsl --shader-model ${_sm} --output "${_d3d_hlsl}"
                        COMMAND "${CMAKE_COMMAND}"
                            "-DIN_FILE=${_d3d_hlsl}"
                            "-DOUT_FILE=${_d3d_hdr}"
                            "-DVAR_NAME=${_hlsl_var}"
                            -P "${PROJECT_SOURCE_DIR}/profiles/p2_common/cmake/embed_shader_text.cmake"
                        DEPENDS "${_src_path}" "${P2_GLSLANG_VALIDATOR}" "${P2_SPIRV_CROSS}"
                            "${PROJECT_SOURCE_DIR}/profiles/p2_common/cmake/embed_shader_text.cmake"
                        VERBATIM
                        COMMENT "Generating single-source D3D11 HLSL ${_src_name} (SM ${_sm}) for ${target_name}")
                    list(APPEND _p2_spv_headers "${_d3d_hdr}")
                    if(_src_name STREQUAL "p2_post.frag")
                        target_compile_definitions(${target_name} PRIVATE P2_HAS_SINGLE_SOURCE_HLSL=1)
                    endif()
                endif()
                if(WIN32 AND P2_SPIRV_CROSS AND P2_DXC)
                    string(REGEX REPLACE "_spv\\.hpp$" "" _shader_name "${_hdr_name}")
                    string(REPLACE "Spv" "Dxil" _dxil_var "${_var_name}")
                    set(_dxil_hdr "${_p2_spv_dir}/${_shader_name}_dxil.hpp")
                    set(_spirv_bin "${_p2_spv_dir}/${_shader_name}.spv")
                    set(_hlsl "${_p2_spv_dir}/${_shader_name}.hlsl")
                    if(_src_name MATCHES "\\.vert$")
                        set(_shader_profile vs_6_0)
                    elseif(_src_name MATCHES "\\.comp$")
                        set(_shader_profile cs_6_0)
                    else()
                        set(_shader_profile ps_6_0)
                    endif()
                    # SPIRV-Cross preserves GLSL descriptor sets as HLSL register spaces.
                    add_custom_command(
                        OUTPUT "${_dxil_hdr}"
                        BYPRODUCTS "${_spirv_bin}" "${_hlsl}"
                        COMMAND "${P2_GLSLANG_VALIDATOR}" -V "${_src_path}" -o "${_spirv_bin}"
                        COMMAND "${P2_SPIRV_CROSS}" "${_spirv_bin}" --hlsl --shader-model 60 --output "${_hlsl}"
                        COMMAND "${P2_DXC}" -E main -T "${_shader_profile}" -O3
                            -Fh "${_dxil_hdr}" -Vn "${_dxil_var}" "${_hlsl}"
                        DEPENDS "${_src_path}" "${P2_GLSLANG_VALIDATOR}" "${P2_SPIRV_CROSS}" "${P2_DXC}"
                        VERBATIM
                        COMMENT "Compiling DXIL shader ${_src_name} for ${target_name}")
                    list(APPEND _p2_spv_headers "${_dxil_hdr}")
                endif()
            endforeach()
            target_sources(${target_name} PRIVATE ${_p2_spv_headers})
            target_include_directories(${target_name} PRIVATE "${_p2_spv_dir}")
            target_compile_definitions(${target_name} PRIVATE P2_HAS_VULKAN_GPU=1)
            if(WIN32 AND P2_SPIRV_CROSS AND P2_DXC)
                target_compile_definitions(${target_name} PRIVATE P2_HAS_D3D12_GPU=1)
                message(STATUS "${target_name}: Direct3D 12 enabled with ${P2_DXC}")
            endif()
        endif()
        if(WIN32 AND TARGET SDL3::SDL3-shared)
            add_custom_command(TARGET ${target_name} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:SDL3::SDL3-shared>
                    $<TARGET_FILE_DIR:${target_name}>
                COMMENT "Copying SDL3.dll next to ${target_name}")
        endif()
    endif()

    if(WIN32 AND MINGW AND P2_COPY_WINDOWS_RUNTIME_DEPS)
        get_filename_component(_p2_mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        # Let FFmpeg DLLs from a standalone prefix (avcodec-*.dll, avutil-*.dll, ...) be staged as well.
        set(_p2_dep_search_dirs "${_p2_mingw_bin}")
        if(P2_AVCODEC_LIB)
            get_filename_component(_p2_ffmpeg_lib_dir "${P2_AVCODEC_LIB}" DIRECTORY)
            if(EXISTS "${_p2_ffmpeg_lib_dir}/../bin")
                list(APPEND _p2_dep_search_dirs "${_p2_ffmpeg_lib_dir}/../bin")
            endif()
        endif()
        # Pass the folder list in a file: Ninja runs POST_BUILD steps inside a nested cmd.exe /C "...", where a
        # "|" separator on the command line was read as a pipe even when quoted.
        set(_p2_dep_dirs_file "${CMAKE_CURRENT_BINARY_DIR}/${target_name}_dll_search_dirs.txt")
        file(WRITE "${_p2_dep_dirs_file}" "${_p2_dep_search_dirs}")
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND}
                "-DTARGET_EXE=$<TARGET_FILE:${target_name}>"
                "-DTARGET_DIR=$<TARGET_FILE_DIR:${target_name}>"
                "-DSEARCH_DIRS_FILE=${_p2_dep_dirs_file}"
                -P "${PROJECT_SOURCE_DIR}/profiles/p2_common/cmake/copy_win_deps.cmake"
            COMMENT "Copying Windows runtime DLL dependencies next to ${target_name}")
    endif()
endfunction()
