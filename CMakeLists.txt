cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "VITASDK is not defined.")
  endif()
endif()

project(vitube C CXX)
include("${VITASDK}/share/vita.cmake" REQUIRED)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -std=gnu11")
add_link_options("LINKER:-z,noexecstack")

set(VITUBE_EXTERNAL "${CMAKE_CURRENT_SOURCE_DIR}/external")
set(VITUBE_FFMPEG_ROOT "${VITUBE_EXTERNAL}/vita-hw-decoder/build/deps/ffmpeg-vita-hw")
set(VITUBE_CURL_ROOT "${VITUBE_EXTERNAL}/vita-https/build/deps/curl-mbedtls")

foreach(marker
    "${VITUBE_FFMPEG_ROOT}/lib/libavcodec.a"
    "${VITUBE_CURL_ROOT}/lib/libcurl.a")
  if(NOT EXISTS "${marker}")
    message(FATAL_ERROR "Missing prerequisite: ${marker}")
  endif()
endforeach()

set(VITA_HW_DECODER_FFMPEG_ROOT "${VITUBE_FFMPEG_ROOT}" CACHE PATH "" FORCE)
set(VITA_HTTPS_CURL_ROOT "${VITUBE_CURL_ROOT}" CACHE PATH "" FORCE)

add_subdirectory("${VITUBE_EXTERNAL}/vita-hw-decoder" "${CMAKE_BINARY_DIR}/packages/vita-hw-decoder")
add_subdirectory("${VITUBE_EXTERNAL}/vita-https"      "${CMAKE_BINARY_DIR}/packages/vita-https")

add_library(vitube_avformat STATIC IMPORTED)
set_target_properties(vitube_avformat PROPERTIES IMPORTED_LOCATION "${VITUBE_FFMPEG_ROOT}/lib/libavformat.a")
add_library(vitube_avcodec STATIC IMPORTED)
set_target_properties(vitube_avcodec PROPERTIES IMPORTED_LOCATION "${VITUBE_FFMPEG_ROOT}/lib/libavcodec.a")
add_library(vitube_avutil STATIC IMPORTED)
set_target_properties(vitube_avutil PROPERTIES IMPORTED_LOCATION "${VITUBE_FFMPEG_ROOT}/lib/libavutil.a")

# jansson is vendored: the vdpm package is built with -fPIC and its GOT
# relocations break vita-elf-create.
add_library(vitube_jansson STATIC
  external/jansson/dump.c external/jansson/error.c external/jansson/hashtable.c
  external/jansson/hashtable_seed.c external/jansson/load.c
  external/jansson/memory.c external/jansson/pack_unpack.c
  external/jansson/strbuffer.c external/jansson/strconv.c
  external/jansson/utf.c external/jansson/value.c external/jansson/version.c)
target_include_directories(vitube_jansson PUBLIC external/jansson)
target_compile_definitions(vitube_jansson PRIVATE HAVE_CONFIG_H)
target_compile_options(vitube_jansson PRIVATE
  -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -fno-pic
  $<$<CONFIG:Release>:-O2> -Wno-format-truncation)

# shine fixed-point MP3 encoder for on-device AAC-to-MP3 downloads (LGPL-2.0).
add_library(vitube_shine STATIC
  external/shine/bitstream.c external/shine/huffman.c
  external/shine/kernels.c external/shine/kernels_arm.c external/shine/kernels_x86.c
  external/shine/l3bitstream.c external/shine/l3loop.c external/shine/l3mdct.c
  external/shine/info.c external/shine/l3subband.c external/shine/layer3.c
  external/shine/resample.c external/shine/reservoir.c
  external/shine/tables.c external/shine/precomputed_tables.c external/shine/psy.c)
target_include_directories(vitube_shine PUBLIC external/shine)
target_compile_definitions(vitube_shine PRIVATE SHINE_NO_ENVIRONMENT)
target_compile_options(vitube_shine PRIVATE
  -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -fno-pic -fsigned-char
  $<$<CONFIG:Release>:-O2>)

# The native PAF frontend is the only frontend.
include(cmake/Paf.cmake)
add_executable(vitube_paf_probe src/paf_ui/runtime.c src/paf_ui/probe.cpp src/paf_ui/search_page.cpp src/paf_ui/account_page.cpp src/paf_ui/channel_page.cpp src/paf_ui/watch_page.cpp src/paf_ui/player_options.cpp src/paf_ui/shorts_page.cpp src/paf_ui/native_settings.cpp
  src/paf_ui/native_dialog.cpp
  src/paf_ui/pull_refresh.c src/paf_ui/live_badge.c src/paf_ui/image_fetch.c src/paf_ui/tab_layout.c src/paf_ui/pop_fade.c src/paf_ui/launch_param.c src/paf_ui/comment_sheet.c
  src/media/live_window.c
  src/paf_ui/widget_position.cpp src/paf_ui/search_headers.cpp src/paf_ui/header_gradient.c src/paf_ui/theme.c src/paf_ui/home_swipe.c src/paf_ui/watch_pager.c src/paf_ui/startup_queue.c src/paf_ui/shorts_swipe.c src/paf_ui/shorts_load.c src/paf_ui/comment_layout.c src/paf_ui/pagination.c
  src/paf_ui/avatars.cpp src/yt/avatar.c src/yt/avatar_lookup.c src/yt/watch_details.c
  src/yt/video_actions.c src/yt/share_qr.c src/yt/comments.c src/net/download.c src/net/mp3_download.c src/net/saved_video.c external/qrcodegen/qrcodegen.c
  src/paf_ui/backend.c src/paf_ui/video_convert.c src/log.c src/store.c src/data_reset.c src/demo_filter.c
  src/ui/strings.c src/ui/strings_table.c src/ui/strings_en.c
  src/net/http.c src/yt/parse.c src/yt/innertube.c src/yt/music.c src/yt/oauth.c src/yt/region.c src/yt/login_qr.c
  src/media/vita_decoder.c src/media/player_source.c src/media/remote_stream.c src/media/hls.c src/media/live_dvr.c src/media/mp3_encode.c)
set_source_files_properties(src/paf_ui/video_convert.c PROPERTIES
  COMPILE_OPTIONS "-mcpu=cortex-a9;-mfpu=neon;-mfloat-abi=hard")
target_include_directories(vitube_paf_probe PRIVATE src external/qrcodegen "${VITUBE_FFMPEG_ROOT}/include")
target_compile_features(vitube_paf_probe PRIVATE cxx_std_11)
target_compile_options(vitube_paf_probe PRIVATE -Wall -Wextra -O2
  # The pinned PAF SharedPtr file view uses the upstream ABI cast.
  $<$<COMPILE_LANGUAGE:CXX>:-fno-strict-aliasing>)
target_link_options(vitube_paf_probe PRIVATE -Wl,--defsym,__sce_headroom=0x2000)
target_link_libraries(vitube_paf_probe PRIVATE vitube_paf
  SceSysmodule_stub SceLibKernel_stub SceDisplay_stub SceCtrl_stub SceAppUtil_stub
  SceIofilemgr_stub SceRtc_stub ScePower_stub SceKernelModulemgr_stub
  VitaHwDecoder::VitaHwDecoder VitaHttps::VitaHttps vitube_jansson vitube_shine
  vitube_avformat vitube_avcodec vitube_avutil)
target_compile_options(vitube_paf_probe PRIVATE -ffunction-sections -fdata-sections)
target_link_options(vitube_paf_probe PRIVATE -Wl,--gc-sections)
# Match NetStream's coexisting application profile. Extended application
# memory claims the space that other applications need while ViTube remains open.
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=0 -s CATEGORY=gdc")
add_dependencies(vitube_paf_probe vitube_resources)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(TARGET vitube_paf_probe POST_BUILD
  COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tools/check_paf_imports.py"
    "$<TARGET_FILE:vitube_paf_probe>" VERBATIM)
# Use VitaSDK's ordinary unsafe application authority, matching the device's
# working NetStream. The PAF sample's 0x...0101 is not this application profile.
set(VITA_MAKE_FSELF_FLAGS "${VITA_MAKE_FSELF_FLAGS} -a 0x2F00000000000001")
vita_create_self(vitube_paf_probe.self vitube_paf_probe UNSAFE NOASLR ATTRIBUTE 2)
# vita-make-fself currently ignores ATTRIBUTE when MEMSIZE is zero.
# Preserve NetStream's zero default budget and encode its boot attribute.
set(VITUBE_PAF_APPLICATION_SELF "${CMAKE_CURRENT_BINARY_DIR}/vitube_paf_probe.application.self")
add_custom_command(OUTPUT "${VITUBE_PAF_APPLICATION_SELF}"
  COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tools/patch_paf_self_boot.py"
    "${CMAKE_CURRENT_BINARY_DIR}/vitube_paf_probe.self"
    "${VITUBE_PAF_APPLICATION_SELF}" --attribute 2
  DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/vitube_paf_probe.self"
    "${CMAKE_SOURCE_DIR}/tools/patch_paf_self_boot.py" VERBATIM)
vita_create_vpk(Tuvia.vpk "TUVI00001"
  "${VITUBE_PAF_APPLICATION_SELF}"
  VERSION "01.00" NAME "Tuvia"
  FILE "${VITUBE_PAF_RESOURCE}" resource/vitube.rco
  FILE sce_sys/icon0.png sce_sys/icon0.png
  FILE sce_sys/pic0.png sce_sys/pic0.png
  FILE sce_sys/livearea/contents/bg0.png sce_sys/livearea/contents/bg0.png
  FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
  FILE sce_sys/livearea/contents/frame1.png sce_sys/livearea/contents/frame1.png
  FILE sce_sys/livearea/contents/frame2.png sce_sys/livearea/contents/frame2.png
  FILE sce_sys/livearea/contents/frame3.png sce_sys/livearea/contents/frame3.png
  FILE sce_sys/livearea/contents/frame4.png sce_sys/livearea/contents/frame4.png
  FILE sce_sys/livearea/contents/frame5.png sce_sys/livearea/contents/frame5.png
  FILE "${VITUBE_FFMPEG_ROOT}/share/licenses/FFmpeg-LGPL-2.1.txt" licenses/FFmpeg-LGPL-2.1.txt
  FILE "${VITUBE_FFMPEG_ROOT}/share/licenses/wiliwili-GPL-3.0.txt" licenses/wiliwili-GPL-3.0.txt
  FILE "${VITUBE_CURL_ROOT}/share/licenses/curl.txt" licenses/curl.txt
  FILE external/vita-https/licenses/certifi-MPL-2.0.txt licenses/certifi-MPL-2.0.txt
  FILE external/sonic/LICENSE licenses/sonic-Apache-2.0.txt
  FILE external/shine/COPYING licenses/shine-LGPL-2.0.txt
  FILE external/qrcodegen/LICENSE licenses/qrcodegen-MIT.txt
  FILE LICENSE licenses/LICENSE-GPL-3.0.txt
  FILE "${VITUBE_PAF_ROOT}/component/LICENSE" licenses/paf-component-MIT.txt
  FILE THIRD_PARTY_NOTICES.md licenses/THIRD_PARTY_NOTICES.md)
