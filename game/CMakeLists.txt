cmake_minimum_required(VERSION 3.20)

# Manhunt static recompilation. Two targets from the same lifted code:
#   host (default): Linux/POSIX bring-up build on xboxrecomp's runtime;
#   Switch (devkitA64 toolchain, NINTENDO_SWITCH): NRO on libnx.
# Built by scripts/game-build.sh. Inputs:
#   XBOXRECOMP_DIR  patched copy of xboxrecomp (game/patches/xboxrecomp/*.patch)
#   MANHUNT_GEN_DIR lifted C from tools.recomp (game-derived: gitignored)
project(manhunt_recomp C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(XBOXRECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/xboxrecomp" CACHE PATH "patched xboxrecomp tree")
set(MANHUNT_GEN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/gen" CACHE PATH "lifted C")
# -O0 makes every guest register access a memory access, so gdb probes read
# exact values (scripts/game-build.sh debug -> game/build/host-O0).
if(NINTENDO_SWITCH)
    set(MANHUNT_GEN_OPT_DEFAULT "-O2")
else()
    set(MANHUNT_GEN_OPT_DEFAULT "-O1")
endif()
set(MANHUNT_GEN_OPT "${MANHUNT_GEN_OPT_DEFAULT}" CACHE STRING "optimisation level for generated code")

add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)
file(GLOB MANHUNT_GEN_SOURCES CONFIGURE_DEPENDS "${MANHUNT_GEN_DIR}/*.c")

# Native replacements shared by both targets (see each file's header).
set(MANHUNT_GAME_SOURCES
    src/recomp_manual.c
    src/xpp_input.c
    src/devmenu.c
    src/d3d_fence.c
    src/d3d_kickoff.c
    src/dsound_hle.c
    src/audio_apu.c
    src/audio_sdl.c
)

if(NINTENDO_SWITCH)
    # Runtime subset: kernel + platform (POSIX layer on newlib/libnx) + the
    # pushbuffer executor and MCPX APU. No OpenSSL: D3D is statically
    # linked in the title, input and audio are native at API level.
    set(XR ${XBOXRECOMP_DIR}/src)
    file(GLOB MANHUNT_RUNTIME_SOURCES
        ${XR}/kernel/*.c
        ${XR}/platform/win32_compat.c
        ${XR}/platform/host_time.c
        ${XR}/platform/recomp_exit_hook.c
        ${XR}/apu/apu_core.c
        ${XR}/apu/apu_vp.c
        ${XR}/apu/apu_dsp.c
        ${XR}/apu/apu_xaudio2.c
        ${XR}/apu/apu_wav.c
    )
    add_executable(manhunt
        src/main_switch.c
        src/guest_regs.S
        src/pad_switch.c
        src/pad_script.c
        src/horizon_compat.c
        src/fps_overlay.c
        src/xbox_gamma.c
        src/horizon_alloc.c
        src/d3d_tiled_lock.c
        src/widescreen.c
        src/transform_trace.c
        src/script_trace.c
        src/script_slice.c
        src/movie_trace.c
        src/nv2a_deko3d.c
        src/gl_host.c
        src/nv2a_gl/nv2a_gl.c
        src/nv2a_gl/gl_api.c
        src/nv2a_gl/gl_psh.c
        src/nv2a_gl/gl_vsh.c
        ${MANHUNT_GAME_SOURCES}
        ${MANHUNT_RUNTIME_SOURCES}
        ${MANHUNT_GEN_SOURCES}
    )
    target_include_directories(manhunt PRIVATE
        src/horizon_include
        src
        ${DEVKITPRO}/portlibs/switch/include/SDL2
        ${MANHUNT_GEN_DIR}
        ${XBOXRECOMP_DIR}/include
        ${XR} ${XR}/kernel ${XR}/platform ${XR}/nv2a ${XR}/apu ${XR}/d3d ${XR}/audio
        ${XR}/input ${XR}/usb ${XR}/video
    )
    # Guest registers in one TLS block (src/guest_regs.S, patch 0042, scripts/post-lift.py).
    target_compile_definitions(manhunt PRIVATE MANHUNT_HORIZON=1 RECOMP_GUEST_REGS_EXTERNAL=1)
    target_compile_options(manhunt PRIVATE -g -fno-strict-aliasing -ffp-contract=off)
    target_link_libraries(manhunt PRIVATE deko3d SDL2 EGL glapi drm_nouveau stdc++)
    # No tiled aperture on Horizon: D3DLOCK_TILED locks get the contiguous
    # alias (src/d3d_tiled_lock.c).
    target_link_options(manhunt PRIVATE -Wl,--wrap=sub_00295EC0)
    # Movie/file-open trace (src/movie_trace.c).
    target_link_options(manhunt PRIVATE -Wl,--wrap=xbox_NtCreateFile)
    # MANHUNT_WIDESCREEN: 4:3 camera view windows widened (src/widescreen.c).
    target_link_options(manhunt PRIVATE -Wl,--wrap=sub_001E80A0)
    # MANHUNT_TRANSFORM_TRACE: first invalid SetTransform source (src/transform_trace.c).
    target_link_options(manhunt PRIVATE -Wl,--wrap=sub_0028DA30)
    # MANHUNT_SCRIPT_TRACE: level script native commands (src/script_trace.c).
    target_link_options(manhunt PRIVATE -Wl,--wrap=sub_00190BD0 -Wl,--wrap=sub_00194BD0 -Wl,--wrap=sub_001977C0)
    # MANHUNT_SCRIPT_SLICE_US: longer per-frame script time slice (src/script_slice.c).
    target_link_options(manhunt PRIVATE -Wl,--wrap=sub_0019F6E0)
    set_source_files_properties(${MANHUNT_RUNTIME_SOURCES} PROPERTIES COMPILE_OPTIONS "-O2;-w")
    # MANHUNT_APU_O3: the audio emulator's voice path at -O3, which vectorises 14 loops instead of 6
    # (the mix-bin loop and the HRTF convolution among them). No -ffast-math and -ffp-contract=off,
    # so no float operation is reordered or fused: the output is the same bit for bit. Off by
    # default until a console A/B (APU voice processing ms/s in [perf]). Changing it does not
    # rebuild apu_vp.o with the Makefile generator: delete the object or use a new build folder.
    option(MANHUNT_APU_O3 "compile the APU voice processor at -O3" OFF)
    if(MANHUNT_APU_O3)
        set_source_files_properties(${XR}/apu/apu_vp.c PROPERTIES COMPILE_OPTIONS "-O3;-w")
    endif()
    find_program(MANHUNT_UAM uam HINTS "${DEVKITPRO}/tools/bin" REQUIRED)
    set(MANHUNT_ROMFS "${CMAKE_CURRENT_BINARY_DIR}/nv2a_romfs")
    dkp_add_asset_target(manhunt_romfs "${MANHUNT_ROMFS}")
    set(MANHUNT_SHADERS)
    foreach(shader nv2a_attribute_vsh nv2a_diffuse_fsh nv2a_texture_fsh)
        if(shader MATCHES "_vsh$")
            set(stage vert)
        else()
            set(stage frag)
        endif()
        set(output "${MANHUNT_ROMFS}/shaders/${shader}.dksh")
        add_custom_command(OUTPUT "${output}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${MANHUNT_ROMFS}/shaders"
            COMMAND "${MANHUNT_UAM}" -s ${stage} -o "${output}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}.glsl"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}.glsl"
            VERBATIM)
        list(APPEND MANHUNT_SHADERS "${output}")
    endforeach()
    add_custom_target(manhunt_shaders DEPENDS ${MANHUNT_SHADERS})
    add_dependencies(manhunt_romfs manhunt_shaders)
    set_property(TARGET manhunt_romfs APPEND PROPERTY DKP_ASSET_FILES ${MANHUNT_SHADERS})
    nx_generate_nacp(manhunt.nacp NAME "Manhunt (recomp)" AUTHOR "baezahuertaelias" VERSION "1.2.0")
    # Optional icon: scripts/game-build-native.sh resizes game/icon.jpg to the
    # 256x256 JPEG the NRO format needs. Without it libnx's default icon is used.
    set(MANHUNT_ICON "${CMAKE_CURRENT_SOURCE_DIR}/build/icon256.jpg")
    if(EXISTS "${MANHUNT_ICON}")
        nx_create_nro(manhunt NACP manhunt.nacp ICON "${MANHUNT_ICON}" ROMFS manhunt_romfs)
    else()
        nx_create_nro(manhunt NACP manhunt.nacp ROMFS manhunt_romfs)
    endif()
else()
    add_subdirectory(${XBOXRECOMP_DIR} ${CMAKE_BINARY_DIR}/xboxrecomp)
    # The guest registers live in src/guest_regs.S on the host too, because the lifted
    # chunks are shared with the Switch build (scripts/post-lift.py, patch 0042).
    target_compile_definitions(xbox_kernel PRIVATE RECOMP_GUEST_REGS_EXTERNAL=1)
    add_executable(manhunt
        src/main.c
        src/pad_script.c
        src/guest_regs.S
        ${MANHUNT_GAME_SOURCES}
        ${MANHUNT_GEN_SOURCES}
    )
    target_include_directories(manhunt PRIVATE
        ${MANHUNT_GEN_DIR}
        ${XBOXRECOMP_DIR}/include
        ${XBOXRECOMP_DIR}/src/apu
        src
    )
    target_link_libraries(manhunt PRIVATE xboxrecomp m)
    target_compile_options(manhunt PRIVATE -g -fno-strict-aliasing -ffp-contract=off)
    set_source_files_properties(src/main.c src/pad_script.c PROPERTIES COMPILE_OPTIONS "-O2;-Wall")
endif()

# Generated code: ~1.5M lines. Switch uses -O2 for the CPU-bound game loop;
# host bring-up keeps -O1. Warnings are the lifter's, not ours.
set_source_files_properties(${MANHUNT_GEN_SOURCES} PROPERTIES COMPILE_OPTIONS "-w;${MANHUNT_GEN_OPT}")
# Profile-guided optimisation (Switch). generate: an instrumented NRO that streams its counts to
# sdmc:/switch/manhunt1_nx/pgo (src/pgo_stream.c); tools/pgo_merge.py turns them into .gcda files in
# MANHUNT_PGO_DIR. use: the optimised NRO. Generate and use must be the SAME build folder and the same
# absolute paths (the .gcda names hold the object paths): build/switch-pgo inside the toolchain container.
set(MANHUNT_PGO "" CACHE STRING "Profile-guided optimisation: generate, use, or empty")
set(MANHUNT_PGO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/pgo-data" CACHE PATH "Folder of the .gcda files")
if(NINTENDO_SWITCH AND MANHUNT_PGO STREQUAL "generate")
    target_compile_options(manhunt PRIVATE -fprofile-generate=${MANHUNT_PGO_DIR} -fprofile-update=single
        -fno-profile-values -fprofile-info-section=gcov_info)
    target_compile_definitions(manhunt PRIVATE MANHUNT_PGO_GENERATE=1)
    target_link_options(manhunt PRIVATE -fprofile-generate=${MANHUNT_PGO_DIR})
    target_sources(manhunt PRIVATE src/pgo_stream.c)
elseif(NINTENDO_SWITCH AND MANHUNT_PGO STREQUAL "use")
    target_compile_options(manhunt PRIVATE -fprofile-use=${MANHUNT_PGO_DIR} -fprofile-correction
        -fprofile-partial-training -fno-profile-values -Wno-missing-profile -Wno-coverage-mismatch)
elseif(NOT MANHUNT_PGO STREQUAL "")
    message(FATAL_ERROR "MANHUNT_PGO must be generate, use, or empty (Switch only)")
endif()
# Investigation builds only: sampling time profile of the lifted code (src/call_profile.c).
option(MANHUNT_CALL_PROFILE "sample lifted call stacks and print the hottest functions every 10 s" OFF)
if(MANHUNT_CALL_PROFILE)
    set_property(SOURCE ${MANHUNT_GEN_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS RECOMP_CALL_PROFILE)
    target_sources(manhunt PRIVATE src/call_profile.c)
endif()
# Investigation builds only: log new call edges in chosen ranges (src/call_edges.c).
option(MANHUNT_CALL_EDGES "log each new lifted call edge touching MANHUNT_CALL_EDGES_RANGES" OFF)
if(MANHUNT_CALL_EDGES)
    set_property(SOURCE ${MANHUNT_GEN_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS RECOMP_CALL_PROFILE)
    target_sources(manhunt PRIVATE src/call_edges.c)
endif()
set_source_files_properties(${MANHUNT_GAME_SOURCES} PROPERTIES COMPILE_OPTIONS "-O2;-Wall")
