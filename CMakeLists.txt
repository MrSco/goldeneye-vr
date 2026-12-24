cmake_minimum_required(VERSION 3.16)
list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)

project(gevr C CXX)
if(WIN32)
  enable_language(RC)   # the PC exes' icon (port/pc/package/gevr.rc)
endif()

# The application targets Meta Quest. Native regression tests use their own
# compiler commands in port/tests and do not need a desktop game target.
# GEVR_HEADLESS builds the dedicated server instead (docs/dedicated-server.md):
# the same game sources on Linux, with no headset, window, sound or input.
#
# GEVR_PLATFORM picks one of three builds of the same game (docs/pc-platforms.md):
#   quest  - the Android app (android/gradlew.bat), the default under the NDK
#   server - the dedicated server; -DGEVR_HEADLESS=ON still selects it
#   pc     - the Windows game: a window with keyboard, mouse and pad
#            (tools/build_pc.py)
#   ios    - iPhone and iPad: the PC flat game with touch controls, drawn
#            with OpenGL ES through ANGLE on Metal (tools/build_ios.sh,
#            docs/mobile-platforms.md); a static library the Xcode app links
#   tvos   - Apple TV: the iOS build without touch, played with a pad, the
#            ROM sent from a phone or computer over the local network
#            (tools/build_tvos.sh, port/tvos, docs/apple-tv.md)
#   visionos - Vision Pro, native: the PC VR game (port/vr, OpenXR) on an
#            OpenXR runtime of its own over Compositor Services and ARKit
#            (port/visionos, docs/visionos-native.md), OpenGL ES through ANGLE;
#            a static library the SwiftUI app links (tools/build_visionos_native.sh)
option(GEVR_HEADLESS "Build the dedicated server (Linux, no headset)" OFF)
if(GEVR_HEADLESS)
  set(GEVR_PLATFORM "server")
elseif(EMSCRIPTEN)
  set(GEVR_PLATFORM "web")
elseif(ANDROID)
  set(GEVR_PLATFORM "quest")
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(GEVR_PLATFORM "ios")
elseif(CMAKE_SYSTEM_NAME STREQUAL "visionOS")
  set(GEVR_PLATFORM "visionos")
elseif(CMAKE_SYSTEM_NAME STREQUAL "tvOS")
  set(GEVR_PLATFORM "tvos")
endif()
set(GEVR_PLATFORM "${GEVR_PLATFORM}" CACHE STRING "quest, server, pc, ios, tvos or visionos")
# The Android phone/tablet APK (docs/mobile-platforms.md): the Quest's library
# with the flat window, launcher and headset stand-ins of the PC flat game in
# place of OpenXR (android/app/build.gradle's "mobile" flavor sets it).
option(GEVR_MOBILE "Android phone/tablet: flat, no OpenXR" OFF)
# The Steam Frame APK (the "frame" flavor, docs/pc-platforms.md "Steam Frame"):
# the Quest's game with Khronos's OpenXR loader, which finds SteamVR in Lepton.
option(GEVR_FRAME "Android OpenXR on any runtime (Steam Frame): Khronos's loader" OFF)
if(GEVR_PLATFORM STREQUAL "server")
  set(GEVR_HEADLESS ON)
elseif(GEVR_PLATFORM STREQUAL "web")
  set(GEVR_WEB ON)
  set(GEVR_PC ON)
elseif(GEVR_PLATFORM STREQUAL "pc")
  set(GEVR_PC ON)
elseif(GEVR_PLATFORM STREQUAL "ios" OR GEVR_PLATFORM STREQUAL "visionos" OR GEVR_PLATFORM STREQUAL "tvos")
  # the PC flat game's sources, built for iOS (GEVR_IOS marks what differs);
  # visionOS: the PC VR game's, with iOS's Apple shell (GEVR_VISIONOS);
  # Apple TV: iOS's game and shell, and what a TV does differently (GEVR_TVOS)
  set(GEVR_PC ON)
  set(GEVR_IOS ON)
  if(GEVR_PLATFORM STREQUAL "visionos")
    set(GEVR_VISIONOS ON)
  elseif(GEVR_PLATFORM STREQUAL "tvos")
    set(GEVR_TVOS ON)
  endif()
  enable_language(OBJC OBJCXX)   # port/ios's UIKit and ANGLE glue
  set(ANGLE_DIR "$ENV{HOME}/angle" CACHE PATH "ANGLE's one place on the Mac (tools/build_angle_apple.sh)")
  if(NOT EXISTS "${ANGLE_DIR}/include/EGL/egl.h")
    message(FATAL_ERROR "No ANGLE headers in ${ANGLE_DIR}/include: run tools/build_angle_apple.sh, or set ANGLE_DIR")
  endif()
elseif(NOT GEVR_PLATFORM STREQUAL "quest" OR NOT ANDROID)
  message(FATAL_ERROR
    "Pick a build: the Quest app through android/gradlew.bat assembleRelease (or assembleDebug), "
    "-DGEVR_PLATFORM=server (or -DGEVR_HEADLESS=ON) for the dedicated server, "
    "or -DGEVR_PLATFORM=pc for Windows or Linux (tools/build_pc.py, tools/build_linux.sh).")
endif()
message(STATUS "GoldenEye VR build: ${GEVR_PLATFORM}")

include(TargetArch)
include(FindPkgConfig)
include(AssetUtils)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Default build type
if (NOT EXISTS ${CMAKE_BINARY_DIR}/CMakeCache.txt)
  if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "" FORCE)
  endif()
endif()

add_subdirectory(port/external/pdphysics)

# Options
set(ROMID "ntsc-final" CACHE STRING "Which ROM to build for: ntsc-final")

if(GEVR_WEB)
  set(TARGET_ARCH "wasm64")
  set(TARGET_IS_64BIT TRUE)
else()
target_architecture(TARGET_ARCH)
if(TARGET_ARCH STREQUAL "i386")
  set(TARGET_ARCH "i686")
endif()

if((TARGET_ARCH MATCHES "unknown") OR (TARGET_ARCH STREQUAL ""))
  message(STATUS "Target arch undetermined, default to arm64 on Android")
  if(ANDROID)
    set(TARGET_ARCH "arm64-v8a")
    set(TARGET_IS_64BIT TRUE)
  endif()
elseif(TARGET_ARCH MATCHES "64")
  set(TARGET_IS_64BIT TRUE)
else()
  set(TARGET_IS_64BIT FALSE)
endif()
endif()

message(STATUS "Target arch: ${TARGET_ARCH}")

if(GEVR_HEADLESS)
  set(TARGET_OS "linux")
elseif(GEVR_WEB)
  set(TARGET_OS "web")
elseif(GEVR_VISIONOS)
  set(TARGET_OS "visionos")
elseif(GEVR_TVOS)
  set(TARGET_OS "tvos")
elseif(GEVR_IOS)
  set(TARGET_OS "ios")
elseif(GEVR_PC AND WIN32)
  set(TARGET_OS "windows")
elseif(GEVR_PC)
  set(TARGET_OS "linux")
else()
  set(TARGET_OS "android")
endif()

set(TARGET_PLATFORM "${TARGET_ARCH}-${TARGET_OS}")
message(STATUS "Target platform: ${TARGET_PLATFORM}")

# Git hash & branch
execute_process(
  COMMAND git rev-parse --short HEAD
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  OUTPUT_VARIABLE VERSION_HASH
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET
)
execute_process(
  COMMAND git rev-parse --abbrev-ref HEAD
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  OUTPUT_VARIABLE VERSION_BRANCH
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET
)

if((VERSION_HASH STREQUAL ""))
  set(VERSION_HASH "vr-quest")
endif()
if((VERSION_BRANCH STREQUAL "") OR (VERSION_BRANCH STREQUAL "HEAD"))
  set(VERSION_BRANCH "main")
endif()

set(VERSION_TARGET "${TARGET_PLATFORM}")
set(VERSION_ARCH "${TARGET_ARCH}")
set(VERSION_ROMID "${ROMID}")
set(VERSION_BUILD "${CMAKE_BUILD_TYPE}")

configure_file("${CMAKE_SOURCE_DIR}/port/include/versioninfo.h.in" "${CMAKE_BINARY_DIR}/port/include/versioninfo.h" @ONLY)

# Definitions
add_definitions(
  -DMATCHING=0
  -DPIRACYCHECKS=0
  -DROM_SIZE=12
  -DAVOID_UB=1
  -D_LANGUAGE_C=1
  -DVERSION=2
  -DVERSION_US=1
  -DLANG_US=1
  -DREFRESH_NTSC=1
  -DGEVR=1
  # US ROM, so the US revision: gepc-ref ntsc-final and the N64 Makefile use
  # BUGFIX_R0. BUGFIX_R1 is the JP/PAL revision and read JP-only state here.
  -DBUGFIX_R0=1
  # The US Makefile builds with these too (gepc-ref ntsc-final): leftover
  # debug checks/prints and the ZX Spectrum emulator menu are in the US ROM.
  -DLEFTOVERDEBUG=1
  -DLEFTOVERSPECTRUM=1
)

if(TARGET_IS_64BIT)
  add_definitions(-DPLATFORM_64BIT=1)
endif()

if(GEVR_HEADLESS OR GEVR_PC)
  if(GEVR_HEADLESS)
    # _GNU_SOURCE: glibc hides the POSIX and BSD names bionic always shows
    add_definitions(-DGEVR_HEADLESS=1 -D_GNU_SOURCE)
  elseif(GEVR_WEB)
    # Emscripten + WebGL2 + pthreads (SharedArrayBuffer): reuses the flat
    # desktop game with GLES 3 / WebGL2 shaders and browser JS/WebRTC services.
    add_definitions(-DGEVR_PC=1 -DGEVR_PC_FLAT=1 -DGEVR_FLAT=1 -DGEVR_WEB=1
      -DGEVR_GLES=1 -D_GNU_SOURCE -DSDL_MAIN_HANDLED -DIMGUI_IMPL_OPENGL_ES3)
    # -fwasm-exceptions: C++ exceptions. Without it every throw aborts the game, the
    # HttpError the friends client and the sync catch too (a 429 from the lobby
    # service ended the browser game); test_web_page.py plays one.
    add_compile_options(-pthread -msimd128 -fwasm-exceptions -sMEMORY64=1 -sUSE_SDL=2 -sUSE_ZLIB=1)
  elseif(WIN32)
    # LLVM-MinGW (UCRT): winpthreads gives the POSIX threads and clocks, and
    # _USE_MATH_DEFINES the M_PI the NDK and glibc define by default
    add_definitions(-DGEVR_PC=1 -D_USE_MATH_DEFINES -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DSDL_MAIN_HANDLED)
  elseif(GEVR_IOS)
    # iOS: GLES 3 through ANGLE (port/ios/ios_angle.mm) in SDL's GL calls'
    # place (port/ios/ios_gl.h), and SDL's UIKit app around the game's main
    # (_FORTIFY_SOURCE off: Apple's checked sprintf macro breaks libultra's
    # own sprintf declaration in include/PR/os.h)
    add_definitions(-DGEVR_PC=1 -DGEVR_IOS=1 -DGEVR_GLES=1 -DSDL_MAIN_HANDLED
      -DGL_SILENCE_DEPRECATION -DIMGUI_IMPL_OPENGL_ES3 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0)
    if(GEVR_VISIONOS)
      # Vision Pro: the PC VR game (GEVR_PCVR) with OpenXR's ES swapchains and
      # EGL binding, answered by port/visionos's runtime (no loader)
      add_definitions(-DGEVR_VISIONOS=1 -DGEVR_PCVR=1
        -DXR_USE_GRAPHICS_API_OPENGL_ES=1 -DXR_USE_PLATFORM_EGL=1)
    elseif(GEVR_TVOS)
      add_definitions(-DGEVR_TVOS=1)
    endif()
  else()
    # Linux (and Steam Frame's userland): glibc as the server's
    add_definitions(-DGEVR_PC=1 -D_GNU_SOURCE -DSDL_MAIN_HANDLED)
  endif()
  # The Quest builds with NDK 25's clang 14, where these are warnings; newer
  # clang makes them errors. Same code, same rules.
  add_compile_options(
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=implicit-function-declaration>
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=int-conversion>
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=incompatible-function-pointer-types>
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=implicit-int>
    -Wno-error=incompatible-pointer-types
  )
else()
  add_definitions(
    -DANDROID=1
    -DXR_USE_PLATFORM_ANDROID=1
    -DXR_USE_GRAPHICS_API_OPENGL_ES=1
  )
endif()

# Compiler options
add_compile_options(
  -fno-inline-functions
  -fno-strict-aliasing
  -funsigned-char
  -fwrapv
  -Wall
  -Wno-address
  -Wno-int-in-bool-context
  -Wno-misleading-indentation
  -Wno-missing-braces
  -Wno-multichar
  -Wno-tautological-compare
  -Wno-unused-but-set-variable
  -Wno-unused-value
  -Wno-unused-variable
  -fdiagnostics-color=always
  -fms-extensions
  -Wno-microsoft
)

add_compile_options($<$<COMPILE_LANGUAGE:C>:-Wno-pointer-sign>)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-function>)
add_compile_options(-Wno-format-security -Wno-invalid-token-paste)

# Google Drive sync's OAuth client (port/pc/gevr_sync_drive.cpp, docs/cloud-sync.md):
# gevr.googleClientId / gevr.googleClientSecret from build/google/oauth.properties,
# never committed. Looked for in GEVR_GOOGLE_OAUTH, this checkout's build/ and the
# main checkout's (a worktree's git common dir). Without it: no Google Drive.
set(GEVR_GOOGLE_OAUTH_FILE "$ENV{GEVR_GOOGLE_OAUTH}")
if(NOT GEVR_GOOGLE_OAUTH_FILE OR NOT EXISTS "${GEVR_GOOGLE_OAUTH_FILE}")
  set(GEVR_GOOGLE_OAUTH_FILE "${CMAKE_SOURCE_DIR}/build/google/oauth.properties")
endif()
if(NOT EXISTS "${GEVR_GOOGLE_OAUTH_FILE}")
  execute_process(COMMAND git rev-parse --path-format=absolute --git-common-dir
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" OUTPUT_VARIABLE GEVR_GIT_COMMON
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(GEVR_GIT_COMMON)
    get_filename_component(GEVR_MAIN_CHECKOUT "${GEVR_GIT_COMMON}" DIRECTORY)
    set(GEVR_GOOGLE_OAUTH_FILE "${GEVR_MAIN_CHECKOUT}/build/google/oauth.properties")
  endif()
endif()
set(GEVR_GOOGLE_ID "")
set(GEVR_GOOGLE_SECRET "")
if(EXISTS "${GEVR_GOOGLE_OAUTH_FILE}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GEVR_GOOGLE_OAUTH_FILE}")
  file(STRINGS "${GEVR_GOOGLE_OAUTH_FILE}" GEVR_GOOGLE_ID REGEX "^gevr\\.googleClientId=")
  file(STRINGS "${GEVR_GOOGLE_OAUTH_FILE}" GEVR_GOOGLE_SECRET REGEX "^gevr\\.googleClientSecret=")
  string(REGEX REPLACE "^[^=]*=" "" GEVR_GOOGLE_ID "${GEVR_GOOGLE_ID}")
  string(REGEX REPLACE "^[^=]*=" "" GEVR_GOOGLE_SECRET "${GEVR_GOOGLE_SECRET}")
  string(STRIP "${GEVR_GOOGLE_ID}" GEVR_GOOGLE_ID)
  string(STRIP "${GEVR_GOOGLE_SECRET}" GEVR_GOOGLE_SECRET)
endif()
set(GEVR_GOOGLE_OAUTH_H "${CMAKE_BINARY_DIR}/port/include/gevr_google_oauth.h")
if(GEVR_GOOGLE_ID AND GEVR_GOOGLE_SECRET)
  file(CONFIGURE OUTPUT "${GEVR_GOOGLE_OAUTH_H}" CONTENT
    "/* made by CMakeLists.txt from build/google/oauth.properties: never commit */\n#define GEVR_GOOGLE_CLIENT_ID \"@GEVR_GOOGLE_ID@\"\n#define GEVR_GOOGLE_CLIENT_SECRET \"@GEVR_GOOGLE_SECRET@\"\n" @ONLY)
  message(STATUS "Google Drive sync: on (${GEVR_GOOGLE_OAUTH_FILE})")
else()
  file(REMOVE "${GEVR_GOOGLE_OAUTH_H}")
  message(STATUS "Google Drive sync: off (no build/google/oauth.properties)")
endif()

# Include directories
set(GEVR_INCLUDES
  "${CMAKE_BINARY_DIR}/port/include"
  "${CMAKE_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}/include"
  "${CMAKE_SOURCE_DIR}/include/PR"
  "${CMAKE_SOURCE_DIR}/port/include"
  "${CMAKE_SOURCE_DIR}/port/fast3d"
  "${CMAKE_SOURCE_DIR}/port/vr"
  "${CMAKE_SOURCE_DIR}/src"
  "${CMAKE_SOURCE_DIR}/src/game"
  "${CMAKE_SOURCE_DIR}/src/libultra/audio"
  "${CMAKE_SOURCE_DIR}/OpenXR/Include"
  "${CMAKE_SOURCE_DIR}/port/include/net"
  "${CMAKE_SOURCE_DIR}/port/src/net"
)

# Libraries
set(LIBS )

# SDL2 & ZLib
if(GEVR_WEB)
  # Emscripten ports provide SDL2 and zlib directly via -sUSE_SDL=2 -sUSE_ZLIB=1
elseif(GEVR_HEADLESS OR GEVR_PC)
  # A static SDL. The server runs its dummy video and audio drivers: the
  # game's own input, audio and system layers compile unchanged and see no
  # devices. The PC build uses the real ones.
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC_PIC ON CACHE BOOL "" FORCE)
  if(GEVR_IOS)
    # ANGLE makes the GL context (port/ios/ios_angle.mm): no EAGL in SDL, and
    # no second set of gl* symbols from Apple's OpenGLES framework
    set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
  endif()
  if(GEVR_VISIONOS)
    # Vision Pro: no SDL window at all (Compositor Services shows the game,
    # port/visionos), so SDL 2.32's UIKit video, which predates visionOS and
    # does not compile for it, stays out. Audio, pads, threads and timers
    # build as they are. No HIDAPI: its iOS backend is not added for visionOS.
    set(SDL_VIDEO OFF CACHE BOOL "" FORCE)
    set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
  endif()
  include(FetchContent)
  FetchContent_Declare(SDL2
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-2.32.8
    GIT_SHALLOW TRUE
    # a lost or changed microphone crashed the voice capture thread on Windows
    PATCH_COMMAND ${CMAKE_COMMAND} -P ${CMAKE_SOURCE_DIR}/cmake/sdl2_wasapi_capture_fix.cmake)
  FetchContent_MakeAvailable(SDL2)
  if(GEVR_VISIONOS)
    # SDL_sysurl.m's iOS 9 fallback (openURL:) is gated on this, and visionOS has none
    target_compile_definitions(SDL2-static PRIVATE SDL_PLATFORM_VISIONOS=1)
  endif()
  if(NOT GEVR_PC)
    # The PC build always uses its own: a zlib.h elsewhere on PATH (Strawberry
    # Perl ships one) is for another compiler
    find_package(ZLIB QUIET)
  endif()
  if(NOT ZLIB_FOUND)
    # none for the target (an aarch64 build from x86-64, tools/gevr_build_server.sh
    # --aarch64): zlib's own source, linked in
    FetchContent_Declare(zlib
      URL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
      URL_HASH SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23)
    FetchContent_MakeAvailable(zlib)
    target_include_directories(zlibstatic INTERFACE "${zlib_SOURCE_DIR}" "${zlib_BINARY_DIR}")
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
  endif()
  list(APPEND LIBS SDL2::SDL2-static)
else()
  find_package(SDL2 QUIET)
  find_package(ZLIB QUIET)
endif()

if(NOT GEVR_HEADLESS AND NOT GEVR_PC AND (NOT SDL2_FOUND OR NOT ZLIB_FOUND))
  include(cmake/android.cmake)
endif()

if(GEVR_HEADLESS OR GEVR_PC)
  # SDL2::SDL2-static above
elseif(TARGET SDL2::SDL2)
  list(APPEND LIBS SDL2::SDL2)
elseif(SDL2_LIBRARY)
  include_directories(SYSTEM "${SDL2_INCLUDE_DIR}")
  list(APPEND LIBS "${SDL2_LIBRARY}")
endif()

if(TARGET ZLIB::ZLIB)
  list(APPEND LIBS ZLIB::ZLIB)
elseif(ZLIB_LIBRARY)
  include_directories(SYSTEM "${ZLIB_INCLUDE_DIR}")
  list(APPEND LIBS "${ZLIB_LIBRARY}")
endif()

if(GEVR_PLATFORM STREQUAL "quest")
  # Graphics
  list(APPEND LIBS GLESv3 EGL log android)

  # OpenXR Loader
  if(GEVR_FRAME)
    add_definitions(-DGEVR_FRAME=1)   # the debrief's stamp names the platform (gevr_speedrun.c)
    # Khronos's Android loader (Maven org.khronos.openxr:openxr_loader_for_android,
    # a prefab package; build.gradle's frame flavor). Meta's below carries Meta's
    # runtime client and looks for nothing else; this one asks the runtime
    # brokers and then /vendor/etc/openxr/1/active_runtime.json, which is how
    # Lepton points at SteamVR. Only the library: the headers stay ours.
    find_package(OpenXR REQUIRED CONFIG)
    get_target_property(GEVR_XR_LOADER_SO OpenXR::openxr_loader IMPORTED_LOCATION)
    message(STATUS "OpenXR: Khronos Android loader (Steam Frame): ${GEVR_XR_LOADER_SO}")
    add_library(openxr_loader SHARED IMPORTED)
    set_target_properties(openxr_loader PROPERTIES IMPORTED_LOCATION "${GEVR_XR_LOADER_SO}")
  else()
    message(STATUS "OpenXR: Using bundled Quest Android loader")
    add_library(openxr_loader SHARED IMPORTED)
    set_target_properties(openxr_loader PROPERTIES
      IMPORTED_LOCATION
      ${CMAKE_SOURCE_DIR}/OpenXR/Libs/Android/arm64-v8a/Release/libopenxr_loader.so
    )
  endif()
endif()

# Source files
# gevr_frame_timing.c / gevr_gpu_timer.cpp: per-XR CPU and asynchronous GPU diagnostics
# gevr_hud_bounds.cpp: fenced ammo-crop readback without render-thread pixel waits
# gevr_collision_slide.c: collision-checked clearance retry for local VR edge slides
# gevr_xr_metrics.cpp: optional runtime performance counters for automated profiling
# gevr_surface_probe.c: opt-in issue #30 diagnostics; gevr_locomotion.c: presentation interpolation
file(GLOB_RECURSE SRC_PORT CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/*.c")
list(FILTER SRC_PORT EXCLUDE REGEX "port/(external|tests)/.*")
# Exclude PD-specific files not used by GoldenEye
list(FILTER SRC_PORT EXCLUDE REGEX ".*(preprocess|pdmain|pdsched|communityart|mpsetups|optionsmenu).*")
# Perfect Dark's ROM asset pipeline (romdata.c) and mod loader (mod.c) are written
# against Perfect Dark's ROM ids, file table and rzip codec, none of which apply to
# GoldenEye. port/src/gevr_romload.c stands in for them; see that file for what
# a GoldenEye replacement has to do.
list(FILTER SRC_PORT EXCLUDE REGEX "port/src/(romdata|mod)\.c$")
# port/vr/vr_pause_menu.cpp added 2026-10-03; port/vr/vr_screen.cpp added 2026-09-20; gevr_setup.c 2026-09-20; port/fast3d/gevr_texpack.cpp 2026-09-25; port/vr/vr_haptics.cpp 2026-09-29; src/game/gevr_heldgun.c 2026-10-04; port/src/gevr_gex.c, gevr_gexmodel.c, gevr_pdanim.c 2026-10-04; src/game/gevr_bot.c, gevr_sndpath.c 2026-10-07; port/src/gevr_bodyslot.c, src/game/gevr_bodyslots.c 2026-10-08; port/src/gevr_touch_model_data.c, src/game/gevr_touch.c 2026-10-09; port/src/gevr_bean.c, gevr_bean_load.c, gevr_bean_tex.c, gevr_bean_logic.c, gevr_bean_world.c 2026-10-11; port/src/gevr_romlayout.c, gevr_romcampaign.c 2026-10-11; port/src/gevr_speedboat.c, src/game/gevr_dam_boat.c 2026-10-11; port/src/gevr_bean_folder.c, gevr_bean_font.c, gevr_bean_images.c 2026-10-11; port/src/gevr_bean_import.c 2026-10-12; port/src/gevr_bean_ce.c 2026-10-19; src/game/gevr_footsteps.c 2026-11-16; port/src/gevr_beanmag.c 2026-11-18; port/src/gevr_n64mag.c 2026-11-21; port/src/gevr_romimport.c 2026-11-26; port/src/gevr_photo.c, gevr_photohead.c 2026-12-04; src/game/gevr_killfeed.c, gevr_pressstart.c 2026-12-05; port/src/gevr_achievements.c, gevr_achievements_card.c, src/game/gevr_achievements_game.c 2026-12-13; port/src/gevr_pad360_model_data.c 2026-12-21; port/src/gevr_kbm_model_data.c 2026-12-21; ROM hack pack loader and converter (touching this line makes the glob re-run)
# port/src/gevr_remote_arms.c added 2026-12-18 (floating VR third-person arms, #423).
# port/src/gevr_fsreplace.c added 2026-12-18 (one file over another: Windows' rename() refuses an existing one).
# ROM hack importer, archive readers and gevr_patch.c
# src/game/gevr_ally.c added 2026-10-17 (refresh the game source glob).
# port/src/gevr_pull.c, src/game/gevr_forcepull.c added 2026-11-05 (force pull).
# src/game/gevr_thirdperson.c added 2026-11-05 (third person, #230).
# port/src/gevr_disarm.c, src/game/gevr_disarmed.c added 2026-11-06 (disarmed guards).
# src/game/gevr_speedrun.c added 2026-11-11 (speedrun timer).
# src/game/gevr_toys.c, port/src/gevr_ragdoll_rise.c added 2026-12-22 (figures get up, and play on online).
# src/game/gevr_diorama.c added 2026-12-22 (what a mission in the Diorama counts for).
# src/game/gevr_ghost.c added 2026-11-11 (ghost race).
# src/game/gevr_mpoptions.c added 2026-11-24 (the in-match Multiplayer Options folder).
# src/game/gevr_talk.c added 2026-12-05 (push to talk's HUD "talking").
# port/src/gevr_settings.c added 2026-11-05 (the settings table, docs/launcher-unify.md).
# port/src/gevr_volumetric.c added 2026-11-23 (volumetric smoke & explosions, #249).
# port/src/gevr_modattach_net.c added 2026-11-26 (mod.attach on the other players, #335).
# port/src/gevr_dlight.c, src/game/gevr_dlights.c added 2026-11-30 (dynamic lights, #386).
# port/vr/vr_mr.cpp added 2026-11-29 (mixed reality mode: Room sky, Window, Diorama).
# src/game/gevr_online.c, port/src/gevr_resume.c added 2026-12-03 (the game's Online folder, Restart Game).
# src/game/gevr_weapondrop.c added 2026-12-18 (Co-op & Horde Drop Weapon, #409).
# port/src/gevr_house.c, gevr_house_nav.c, gevr_house_tiles.c, gevr_house_stan.c and gevr_house_pads.c added 2026-12-03 (the scanned home, docs/house-mixed-reality.md); gevr_house_occlude.c 2026-12-04 (its see-through surfaces); gevr_house_decal.c 2026-12-04 (marks on it); gevr_house_breach.c 2026-12-04 (breaches in its outside walls).
file(GLOB_RECURSE SRC_PORT_CXX "${CMAKE_SOURCE_DIR}/port/*.cpp")
list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/(external|tests)/.*")
# port/server: the dedicated server's main and the headset, renderer and
# launcher entry points it answers in their place (GEVR_HEADLESS only).
list(FILTER SRC_PORT EXCLUDE REGEX "port/server/.*")
list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/server/.*")
# port/visionos: Vision Pro's OpenXR runtime, EGL and window (GEVR_VISIONOS only,
# added by its target below)
list(FILTER SRC_PORT EXCLUDE REGEX "port/visionos/.*")
list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/visionos/.*")
# port/flat: the headset's answers when there isn't one (server and PC);
# port/pc: the Windows game's window, host and launcher stand-ins (PC only);
# port/web: the Emscripten/WebGL2 browser shell, WebRTC and IndexedDB glue.
list(FILTER SRC_PORT EXCLUDE REGEX "port/(flat|pc|web)/.*")
list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/(flat|pc|web)/.*")
file(GLOB SRC_FLAT CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/flat/*.c" "${CMAKE_SOURCE_DIR}/port/flat/*.cpp")
# a flat game's window, renderer hand-off and launcher input (PC flat, Android mobile)
file(GLOB SRC_FLAT_WINDOW CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/flat/window/*.cpp")
if(GEVR_MOBILE)
  # As the PC flat game: port/vr's settings, screen target, launcher, friends,
  # Discord and ImGui, plus the JNI glue the Java services need; no OpenXR.
  list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/vr/.*")
  list(APPEND SRC_PORT_CXX
    "${CMAKE_SOURCE_DIR}/port/vr/vr_settings.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_screen.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_menus.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_friends.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_ghosts.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_discord.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_pause_menu.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/gevr_loading.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_haptics.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_mr.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_android_jni.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui_draw.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui_tables.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui_widgets.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui_impl_opengl3.cpp")
  list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/fast3d/gfx_(android|sdl2)\\.cpp$")
  list(APPEND SRC_PORT ${SRC_FLAT} ${SRC_FLAT_WINDOW})
  add_definitions(-DGEVR_FLAT=1 -DGEVR_MOBILE=1)
endif()
if(GEVR_PC)
  # Kept from port/vr as on the server: the settings, the log and miniz.
  # fast3d stays (it draws into the window) without its Android window.
  list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/vr/.*")
  list(APPEND SRC_PORT_CXX "${CMAKE_SOURCE_DIR}/port/vr/vr_settings.cpp")
  # the per-gun vibration table: a pad's rumble reads it (input.c gevrRumbleGunfire)
  list(APPEND SRC_PORT_CXX "${CMAKE_SOURCE_DIR}/port/vr/vr_haptics.cpp")
  # the Diorama, without its GL: a flat screen's spectator watches it (docs/spectator.md)
  list(APPEND SRC_PORT_CXX "${CMAKE_SOURCE_DIR}/port/vr/vr_mr.cpp")
  # the Quest's virtual-screen target: the flat frame is drawn as on the headset
  list(APPEND SRC_PORT_CXX "${CMAKE_SOURCE_DIR}/port/vr/vr_screen.cpp")
  # the Quest's launcher and friends list in the window (port/pc/pc_launcher.cpp)
  list(APPEND SRC_PORT_CXX
    "${CMAKE_SOURCE_DIR}/port/vr/vr_menus.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_friends.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_ghosts.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_discord.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/vr_pause_menu.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/gevr_loading.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui_draw.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui_tables.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui_widgets.cpp"
    "${CMAKE_SOURCE_DIR}/port/vr/imgui/imgui_impl_opengl3.cpp")
  # the app's version, as the Quest's (android/app/build.gradle versionName)
  file(STRINGS "${CMAKE_SOURCE_DIR}/android/app/build.gradle" GEVR_VERSION_LINE REGEX "versionName \"[^\"]+\"")
  string(REGEX REPLACE ".*versionName \"([^\"]+)\".*" "\\1" GEVR_APP_VERSION "${GEVR_VERSION_LINE}")
  add_definitions(-DGEVR_APP_VERSION="${GEVR_APP_VERSION}")
  message(STATUS "GoldenEye VR version: ${GEVR_APP_VERSION}")
  # gfx_sdl2.cpp is the Quest's window and PDVR's PCVR mirror (P2); the flat
  # window is port/pc/pc_window.cpp, from Dab's Mod
  list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/fast3d/gfx_(android|sdl2)\\.cpp$")
  file(GLOB SRC_PC CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/pc/*.c" "${CMAKE_SOURCE_DIR}/port/pc/*.cpp")
  if(GEVR_WEB)
    list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/src/net/net_ice\\.cpp$")
    file(GLOB SRC_WEB CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/web/*.c" "${CMAKE_SOURCE_DIR}/port/web/*.cpp")
    # the PC's friends client, as is (friends, invites, search, ghost boards):
    # its HTTP is the browser's (port/web/web_http.cpp), its files /data's IndexedDB
    list(APPEND SRC_WEB
      "${CMAKE_SOURCE_DIR}/port/pc/pc_http.cpp"
      "${CMAKE_SOURCE_DIR}/port/pc/pc_files.cpp"
      "${CMAKE_SOURCE_DIR}/port/pc/pc_friends.cpp"
      # the cross-platform sync (Google Drive), on its own threads: the browser's
      # HTTP blocks only there (docs/cloud-sync.md)
      "${CMAKE_SOURCE_DIR}/port/pc/gevr_sync.cpp"
      "${CMAKE_SOURCE_DIR}/port/pc/gevr_sync_core.cpp"
      "${CMAKE_SOURCE_DIR}/port/pc/gevr_sync_drive.cpp"
      "${CMAKE_SOURCE_DIR}/port/pc/gevr_sync_files.cpp")
    list(APPEND SRC_PORT ${SRC_FLAT} ${SRC_FLAT_WINDOW} ${SRC_WEB})
  else()
    list(APPEND SRC_PORT ${SRC_FLAT} ${SRC_FLAT_WINDOW} ${SRC_PC})
  endif()
endif()
if(GEVR_HEADLESS)
  # Kept from port/vr: the settings (goldeneye-vr.ini), the log and miniz.
  # Everything that draws, reads the headset or runs the launcher is left out;
  # port/src/main.c boots the server as it boots the headset.
  list(FILTER SRC_PORT EXCLUDE REGEX "port/fast3d/.*")
  list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/fast3d/.*")
  list(FILTER SRC_PORT_CXX EXCLUDE REGEX "port/vr/.*")
  list(APPEND SRC_PORT_CXX "${CMAKE_SOURCE_DIR}/port/vr/vr_settings.cpp" "${CMAKE_SOURCE_DIR}/port/vr/vr_mr.cpp")
  file(GLOB SRC_SERVER CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/server/*.c" "${CMAKE_SOURCE_DIR}/port/server/*.cpp")
  list(APPEND SRC_PORT ${SRC_SERVER} ${SRC_FLAT})
endif()

# Dab's Fast3D build restores inlining locally; keep the original game's
# no-inlining/aliasing/arithmetic flags and floating-point semantics intact.
# OFF provides a compiler-only A/B control for Quest profiling.
option(GEVR_FAST3D_INLINE "Allow Fast3D function inlining in optimized builds" ON)
if(GEVR_FAST3D_INLINE)
  set(SRC_FAST3D_CXX ${SRC_PORT_CXX})
  list(FILTER SRC_FAST3D_CXX INCLUDE REGEX "port/fast3d/[^/]+\\.cpp$")
  set_property(SOURCE ${SRC_FAST3D_CXX} APPEND PROPERTY COMPILE_OPTIONS
    "$<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-finline-functions>")
endif()

file(GLOB_RECURSE SRC_GAME CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/game/*.c")

# indy_comms.c drives the cartridge port to talk to an SGI Indy dev host.
# ob.c still routes unbound files through it, so on a headset it faults.
# port/src/gevr_indy_stub.c reports failure instead.
list(FILTER SRC_GAME EXCLUDE REGEX "src/game/indy_comms\.c$")

# GoldenEye's own engine layer: boot (boss.c), scheduler (sched.c), frame
# rate (fr.c), memory, ROM and video plumbing. Only src/game was globbed
# before, which is why bossEntry, osCreateScheduler, g_StageNum and g_ViModes
# had no definitions to link against.
#
# Excluded: these drive N64 hardware the headset does not have, and the port
# layer already provides the service in each case.
#   crash.c                - do not compile yet
#   sched.c                - RSP task + VI scheduling; the port drives frames
#   motor.c                - rumble pak; port/src/libultra.c stubs osPfs*
#   tlb_manage.c           - MIPS TLB
#   rmon.c                 - the N64 remote debug monitor
#   init.c                 - N64 boot: osInitialize, PI manager, TLB setup.
#                            The port boots through port/src/main.c instead.
# Audio (music.c, snd.c, audi.c) is linked; soft mixer + SDL playback.
file(GLOB SRC_ENGINE "${CMAKE_SOURCE_DIR}/src/*.c")
list(FILTER SRC_ENGINE EXCLUDE REGEX
     "src/(crash|sched|motor|tlb_manage|init|rmon)\.c$")
if(GEVR_PC)
  # The decomp's own libc (sprintf returns written-1, strcpy, isalpha...): on
  # the Quest the C library's versions are the ones the game's library binds
  # to (fast3d's shader text depends on a standard sprintf), so the PC build
  # leaves these out and links the C runtime's, rather than letting them
  # replace it for the renderer too.
  list(FILTER SRC_ENGINE EXCLUDE REGEX "src/(sprintf|str)\.c$")
endif()
# GoldenEye's game data: level backgrounds, character and weapon models,
# animation tables and fonts. The decomp links these into the binary rather
# than reading them out of a ROM at runtime, and they were never globbed,
# which left roughly 900 asset symbols undefined at link time.
#
# *.inc.c files are #included by the others and are not compiled on their own.
#
# Only the decompiled render-state lists and image tables are linked: every
# piece of Rare's actual content - animations, fonts, glyphs, briefings, the
# Rareware logo, level data, text - is read out of the player's own cartridge
# at runtime (gevr_romload.c, gevr_rarelogo.c), so the app carries none of it.
set(SRC_ASSETS
  "${CMAKE_SOURCE_DIR}/assets/font_dl.c"
  "${CMAKE_SOURCE_DIR}/assets/oddtextures.c"
)

# obseg/{stan,bg,setup,text} hold one ROM segment per level, and each segment
# defines the same global names (intro, propDefs, pathwaypoints, padlist...).
# They are meant to be loaded one at a time at runtime, not linked together -
# 3431 symbol names collide across them. They need the ROM/file loader that
# port/src/gevr_romload.c describes; until then they stay out of the link.
list(FILTER SRC_ASSETS EXCLUDE REGEX "assets/obseg/(stan|bg|setup|text)/")

file(GLOB SRC_INFLATE "${CMAKE_SOURCE_DIR}/src/inflate/*.c")
file(GLOB SRC_LIB_GU "${CMAKE_SOURCE_DIR}/src/libultra/gu/*.c")
file(GLOB SRC_LIB_AUDIO "${CMAKE_SOURCE_DIR}/src/libultra/audio/*.c")
file(GLOB SRC_LIB_AUDIO_RE "${CMAKE_SOURCE_DIR}/src/libultrare/audio/*.c")
# Host-endian ALBank conversion used when binding music ctl banks from ROM.
set(SRC_SEGAUDIO
  "${CMAKE_SOURCE_DIR}/port/src/preprocess/segaudio.c"
  "${CMAKE_SOURCE_DIR}/port/src/preprocess/common.c"
)

set(SRC_NET
  "${CMAKE_SOURCE_DIR}/port/external/enet.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/netbuf.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/net_core.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/net_objects.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/net_match.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/net_coop.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/net_coop_menu.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/net_voice.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/net_spatial.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/net_discovery.c"
  "${CMAKE_SOURCE_DIR}/port/src/net/net_player_sync.c"
)
if(NOT GEVR_WEB)
  list(APPEND SRC_NET "${CMAKE_SOURCE_DIR}/port/src/net/net_ice.cpp")
endif()

# Igor Pavlov's LZMA SDK (public domain), Dab's Mod's cut-down copy: reads the
# player's own GoldenEye XBLA .7z (port/src/gevr_bean_import.c)
set(SRC_LZMA)
foreach(name 7zAlloc 7zBuf 7zCrc 7zCrcOpt 7zDec 7zFile 7zIn 7zStream Alloc Bcj2 Bra Bra86 BraIA64 CpuArch Delta Lzma2Dec LzmaDec)
  list(APPEND SRC_LZMA "${CMAKE_SOURCE_DIR}/port/external/lzma/${name}.c")
endforeach()

# Lua 5.4 (port/external/lua, MIT): mods' scripts (port/src/gevr_modscript.c,
# docs/mod-system.md). Only what a sandboxed mod runs: the core, the auxiliary
# library and the base, coroutine, math, string, table and utf8 libraries; no io,
# os, package or debug (port/external/lua/README.md).
set(SRC_LUA)
foreach(name lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring
             ltable ltm lundump lvm lzio lauxlib lbaselib lcorolib lmathlib lstrlib ltablib lutf8lib)
  list(APPEND SRC_LUA "${CMAKE_SOURCE_DIR}/port/external/lua/${name}.c")
endforeach()
# A library of its own: the game's include/ holds the N64's stdlib.h, stddef.h
# and string.h, which Lua (written for the C library's) must not see. Every
# target links ${LIBS}; Apple's archives merge it in by name (GEVR_*_DEPS).
add_library(gevr_lua STATIC ${SRC_LUA})
set_target_properties(gevr_lua PROPERTIES POSITION_INDEPENDENT_CODE ON)
list(APPEND LIBS gevr_lua)

# The patch half of HDiffPatch (port/external/hdiffpatch, MIT), Dab's Mod's copy
# with its glue: applies the GoldenEye XBLA Community Edition updater the player
# supplies to their imported release (port/src/gevr_bean_ce.c). Its files include
# one another from its own root; built without its threads and window diffs.
set(HDP_DIR "${CMAKE_SOURCE_DIR}/port/external/hdiffpatch")
set(SRC_HDP
  "${HDP_DIR}/hdpglue.c"
  "${HDP_DIR}/file_for_patch.c"
  "${HDP_DIR}/libHDiffPatch/HPatch/patch.c"
  "${HDP_DIR}/libHDiffPatch/HDiff/private_diff/limit_mem_diff/adler_roll.c"
  "${HDP_DIR}/dirDiffPatch/dir_patch/dir_patch.c"
  "${HDP_DIR}/dirDiffPatch/dir_patch/dir_patch_tools.c"
  "${HDP_DIR}/dirDiffPatch/dir_patch/new_dir_output.c"
  "${HDP_DIR}/dirDiffPatch/dir_patch/new_stream.c"
  "${HDP_DIR}/dirDiffPatch/dir_patch/ref_stream.c"
  "${HDP_DIR}/dirDiffPatch/dir_patch/res_handle_limit.c"
)
set_source_files_properties(${SRC_HDP} PROPERTIES
  INCLUDE_DIRECTORIES "${HDP_DIR}"
  COMPILE_DEFINITIONS "_GNU_SOURCE;_FILE_OFFSET_BITS=64;_IS_USED_MULTITHREAD=0;_IS_NEED_WINDOW_DIFF=0"
  COMPILE_OPTIONS "-w;-O2"
)

include(FetchContent)
if(GEVR_HEADLESS OR GEVR_PC)
  # The server (and the PC exe) is one file: opus inside it, not a libopus.so.0 a clean Linux
  # lacks (libjuice's BUILD_SHARED_LIBS option, ON, made it shared from the
  # second configure on; the test.16 downloads needed libopus0 installed).
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "Static libraries in the server" FORCE)
endif()
set(OPUS_BUILD_TESTING OFF CACHE BOOL "Do not build Opus tests" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "Do not build Opus tools" FORCE)
set(OPUS_INSTALL OFF CACHE BOOL "Do not install Opus" FORCE)
# The mirror second: CMake 3.22's curl fails on downloads.xiph.org ("Error in the
# HTTP2 framing layer", 2026-11-11) and fetches its redirect target fine.
FetchContent_Declare(opus
  URL https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz https://ftp.osuosl.org/pub/xiph/releases/opus/opus-1.6.1.tar.gz
  URL_HASH SHA256=6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1)
FetchContent_MakeAvailable(opus)
target_compile_options(opus PRIVATE $<$<CONFIG:Debug>:-O2>)

if(NOT GEVR_WEB)
  set(NO_SERVER ON CACHE BOOL "Build only the libjuice ICE client" FORCE)
  set(NO_TESTS ON CACHE BOOL "Do not build libjuice tests" FORCE)
  set(LIBJUICE_ALIAS_STATIC ON)   # LibJuice::LibJuice = juice-static: libdatachannel shares it
  add_subdirectory(port/external/libjuice)
endif()

# WebRTC DataChannels (libdatachannel), so browser players and native players meet
# (docs/web-platform.md): a host answers a browser's WebRTC offer as well as a native
# juice one, and a native client joins a browser-hosted game over WebRTC. On in every
# native build; the browser build has the browser's own WebRTC. TLS for DTLS is Mbed TLS
# (built from source on every platform), and libdatachannel links the game's libjuice.
# Offline or behind a slow mirror: -DFETCHCONTENT_SOURCE_DIR_LIBDATACHANNEL=<clone> and
# -DFETCHCONTENT_SOURCE_DIR_MBEDTLS=<clone> (with their submodules).
# (a new name, not GEVR_WEBRTC: build folders cached that one OFF, its old default)
option(GEVR_BROWSER_CROSSPLAY "WebRTC DataChannels (libdatachannel) for browser crossplay" ON)
set(GEVR_WEBRTC_LIB "")
set(GEVR_WEBRTC_ARCHIVES "")
set(GEVR_WEBRTC_ARCHIVE_FILES "")
if(GEVR_BROWSER_CROSSPLAY AND NOT GEVR_WEB)
  # nothing is installed from here: no install rules, no export sets (libdatachannel's
  # would want the game's libjuice exported)
  set(CMAKE_SKIP_INSTALL_RULES ON)
  # static libraries, inside the game (Android builds shared by default: no stray .so in the APK)
  set(GEVR_SHARED_BEFORE_RTC ${BUILD_SHARED_LIBS})
  set(BUILD_SHARED_LIBS OFF)
  set(ENABLE_PROGRAMS OFF CACHE BOOL "No Mbed TLS programs" FORCE)
  set(ENABLE_TESTING OFF CACHE BOOL "No Mbed TLS tests" FORCE)
  set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "Mbed TLS warnings are not errors here" FORCE)
  set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
  set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
  set(MBEDTLS_USER_CONFIG_FILE "${CMAKE_SOURCE_DIR}/port/external/mbedtls_gevr_config.h" CACHE FILEPATH "DTLS-SRTP for libdatachannel" FORCE)
  # the same release the Quest's curl uses below (one declaration wins: keep them equal)
  FetchContent_Declare(mbedtls
    URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.7/mbedtls-3.6.7.tar.bz2
    URL_HASH SHA256=a7e8bcbec0e6f761b4af24f25677626b35f762f68eef79c08677a363212d11f6)
  FetchContent_MakeAvailable(mbedtls)
  add_library(MbedTLS::MbedTLS INTERFACE IMPORTED GLOBAL)
  set_target_properties(MbedTLS::MbedTLS PROPERTIES INTERFACE_LINK_LIBRARIES "mbedtls;mbedx509;mbedcrypto")

  set(USE_MBEDTLS ON CACHE BOOL "libdatachannel: Mbed TLS" FORCE)
  set(USE_GNUTLS OFF CACHE BOOL "" FORCE)
  set(USE_NICE OFF CACHE BOOL "libdatachannel: libjuice" FORCE)
  set(USE_SYSTEM_JUICE ON CACHE BOOL "libdatachannel: the game's libjuice" FORCE)
  set(LibJuice_FOUND TRUE)   # FindLibJuice.cmake finds the target and sets nothing
  set(NO_MEDIA ON CACHE BOOL "libdatachannel: no SRTP/media" FORCE)
  set(NO_WEBSOCKET ON CACHE BOOL "libdatachannel: no WebSocket" FORCE)
  set(NO_EXAMPLES ON CACHE BOOL "libdatachannel: no examples" FORCE)
  set(NO_TESTS ON CACHE BOOL "libdatachannel: no tests" FORCE)
  FetchContent_Declare(libdatachannel
    GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
    GIT_TAG v0.22.6
    GIT_SHALLOW TRUE
    GIT_SUBMODULES deps/plog deps/usrsctp)   # not deps/json: only the examples use it (and its long file names break Windows checkouts)
  # CMake 4 (the Mac's) refuses plog's and usrsctp's old cmake_minimum_required; older CMake ignores this
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  FetchContent_MakeAvailable(libdatachannel)
  unset(CMAKE_POLICY_VERSION_MINIMUM)
  # only the static library: the shared one would want a shared libjuice
  set_target_properties(datachannel PROPERTIES EXCLUDE_FROM_ALL ON)
  # v0.22.6 uses std::transform without <algorithm>, which libc++ does not bring in by itself
  target_compile_options(datachannel-static PRIVATE "SHELL:-include algorithm")
  if(WIN32)
    # usrsctp uses windows.h's min/max macros, which the PC build's NOMINMAX takes away
    target_compile_options(usrsctp PRIVATE -UNOMINMAX)
  endif()
  add_compile_definitions(GEVR_WEBRTC=1)
  set(GEVR_WEBRTC_LIB LibDataChannel::LibDataChannelStatic)
  # what an Apple archive (libtool) folds in beside the game
  set(GEVR_WEBRTC_ARCHIVES datachannel-static usrsctp mbedtls mbedx509 mbedcrypto)
  foreach(extra everest p256m)
    if(TARGET ${extra})
      list(APPEND GEVR_WEBRTC_ARCHIVES ${extra})
    endif()
  endforeach()
  foreach(lib ${GEVR_WEBRTC_ARCHIVES})
    list(APPEND GEVR_WEBRTC_ARCHIVE_FILES "$<TARGET_FILE:${lib}>")
  endforeach()
  set(BUILD_SHARED_LIBS ${GEVR_SHARED_BEFORE_RTC})
  message(STATUS "WebRTC DataChannels (libdatachannel + Mbed TLS): ON")
endif()

set(SRC
  ${SRC_PORT}
  ${SRC_PORT_CXX}
  ${SRC_NET}
  ${SRC_GAME}
  ${SRC_ENGINE}
  ${SRC_ASSETS}
  ${SRC_INFLATE}
  ${SRC_LIB_GU}
  ${SRC_LIB_AUDIO}
  ${SRC_LIB_AUDIO_RE}
  ${SRC_SEGAUDIO}
  ${SRC_LZMA}
  ${SRC_HDP}
)

# Build id for the launcher (port/cmake/buildid.cmake), regenerated every build.
set(GEVR_BUILDID_C "${CMAKE_BINARY_DIR}/gevr_buildid.c")
add_custom_target(gevr_buildid
  COMMAND "${CMAKE_COMMAND}" -DSRC_DIR=${CMAKE_SOURCE_DIR} -DOUT=${GEVR_BUILDID_C}
          -P "${CMAKE_SOURCE_DIR}/port/cmake/buildid.cmake"
  BYPRODUCTS "${GEVR_BUILDID_C}"
  VERBATIM)
list(APPEND SRC "${GEVR_BUILDID_C}")

if(ANDROID OR GEVR_PLATFORM STREQUAL "pc")
  include(cmake/archive.cmake)
  list(APPEND LIBS archive_static)
endif()

if(GEVR_HEADLESS)
  # The dedicated server: one executable, no Steam Audio (net_spatial.c falls
  # back without it) and no OpenXR loader.
  add_executable(gevr-server ${SRC})
  add_dependencies(gevr-server gevr_buildid)
  target_include_directories(gevr-server PRIVATE ${GEVR_INCLUDES})
  target_compile_options(gevr-server PRIVATE -include "${CMAKE_BINARY_DIR}/port/include/versioninfo.h")
  target_link_libraries(gevr-server ${LIBS} juice-static ${GEVR_WEBRTC_LIB} opus gevr_physics m pthread dl)
  return()
endif()

if(GEVR_PC)
  if(GEVR_WEB)
    # Emscripten + WebGL2 + pthreads (SharedArrayBuffer) browser build.
    # Produces gevr.js + gevr.wasm alongside port/web/shell/*, and from the
    # same objects gevr-compat.js + gevr-compat.wasm: wasm64 lowered to 32-bit
    # memory by Binaryen (MEMORY64=2) for browsers without Memory64 (Safari,
    # so every iPhone and iPad). Pointers stay 64-bit inside, so the structs
    # are laid out as on every other build; the page picks one
    # (port/web/shell/app.js). Off for a quicker local build.
    option(GEVR_WEB_COMPAT "Also link the 32-bit-memory build for Safari" ON)
    add_library(gevr_web_objs OBJECT ${SRC})
    add_dependencies(gevr_web_objs gevr_buildid)
    target_include_directories(gevr_web_objs PRIVATE ${GEVR_INCLUDES} "${CMAKE_SOURCE_DIR}/port/web")
    target_compile_options(gevr_web_objs PRIVATE
      "SHELL:-include \"${CMAKE_BINARY_DIR}/port/include/versioninfo.h\"")
    target_link_libraries(gevr_web_objs PRIVATE opus gevr_physics gevr_lua)   # gevr_lua: mods' scripts (the other targets take it in ${LIBS})
    set(GEVR_WEB_TARGETS gevr)
    if(GEVR_WEB_COMPAT)
      list(APPEND GEVR_WEB_TARGETS gevr-compat)
    endif()
    foreach(web_target ${GEVR_WEB_TARGETS})
    if(web_target STREQUAL "gevr-compat")
      set(GEVR_WEB_MEMORY64 2)
    else()
      set(GEVR_WEB_MEMORY64 1)
    endif()
    add_executable(${web_target} $<TARGET_OBJECTS:gevr_web_objs>)
    set_target_properties(${web_target} PROPERTIES SUFFIX ".js")
    target_link_libraries(${web_target} PRIVATE opus gevr_physics gevr_lua)
    target_link_options(${web_target} PRIVATE
      -pthread
      -msimd128
      -fwasm-exceptions
      -sMEMORY64=${GEVR_WEB_MEMORY64}
      -sUSE_SDL=2
      -sUSE_ZLIB=1
      -sUSE_WEBGL2=1
      -sFULL_ES3=1
      -sMIN_WEBGL_VERSION=2
      -sMAX_WEBGL_VERSION=2
      -sALLOW_MEMORY_GROWTH=1
      # Everything above 0x10000000: below it a display-list word is an N64 segment
      # offset (gfx_pc.cpp seg_addr), and wasm64's addresses are all under 4 GB.
      # The first 256 MB are reserved, not touched; the sizes below add them.
      -sGLOBAL_BASE=268435456
      -sINITIAL_MEMORY=536870912
      -sMAXIMUM_MEMORY=1342177280
      -sSTACK_SIZE=4194304
      -sPTHREAD_POOL_SIZE=6
      -sFORCE_FILESYSTEM=1
      -lidbfs.js
      -sNO_EXIT_RUNTIME=1
      -sMODULARIZE=1
      -sEXPORT_NAME=createGevrModule
      "-sEXPORTED_RUNTIME_METHODS=['callMain','FS','IDBFS','ENV','ccall','cwrap','UTF8ToString','stringToUTF8','lengthBytesUTF8','HEAPU8','HEAPU32','HEAP16']"
      "-sEXPORTED_FUNCTIONS=['_main','_malloc','_free','_gevrWebAudioInfo','_gevrWebMenuMode','_gevrWebOnRomReady','_gevrWebSetJoinCode','_gevrWebSetWatchCode','_gevrWebNetPush','_gevrWebNetState','_gevrWebNetSdp','_gevrWebLobbyPushEvent','_gevrWebSpecPush','_gevrWebType','_gevrWebPadRescan']"
      "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/port/pc/package/gevr_logo.rgba@/gevr_logo.rgba\""
      "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/port/pc/package/gevr_icon.rgba@/gevr_icon.rgba\""
    )
    endforeach()
    file(GLOB GEVR_WEB_SHELL CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/web/shell/*")
    foreach(shell_file ${GEVR_WEB_SHELL})
      get_filename_component(shell_name "${shell_file}" NAME)
      add_custom_command(TARGET gevr POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${shell_file}" "$<TARGET_FILE_DIR:gevr>/${shell_name}")
    endforeach()
    return()
  endif()
  # The Windows game (docs/pc-platforms.md), two exes from the same sources:
  #   GoldenEyeVR      the flat game: a window, keyboard, mouse and pads,
  #                    port/flat's headset that isn't there (GEVR_PC_FLAT)
  #   GoldenEyeVR-VR   PC VR: the Quest's own VR layer (port/vr, OpenXR on
  #                    desktop GL) and window (gfx_sdl2.cpp, PDVR's mirror)
  # Each is one exe with the C++ runtime and winpthreads linked in; Steam
  # Audio's phonon.dll and (PC VR) Khronos's openxr_loader.dll go beside them.
  set(GEVR_STEAMAUDIO_WIN "" CACHE PATH "Folder with Steam Audio 4.8.1's Windows phonon.dll and phonon.lib")
  set(GEVR_OPENXR_WIN "" CACHE PATH "Folder with Khronos's Windows x64 openxr_loader.lib and openxr_loader.dll")
  set(GEVR_STEAMAUDIO_LINUX "" CACHE PATH "Folder with Steam Audio 4.8.1's Linux x64 libphonon.so")
  if(GEVR_VISIONOS)
    # Vision Pro, native (docs/visionos-native.md): PC VR's sources (port/vr
    # in, port/flat out) in one static library for the SwiftUI app
    # (port/visionos/project.yml). port/visionos stands in for the OpenXR
    # loader and runtime (Compositor Services, ARKit, GameController) and for
    # gfx_sdl2.cpp's window (there is none); iOS's NSURLSession HTTP stays.
    set(SRC_VOS ${SRC})
    list(FILTER SRC_VOS EXCLUDE REGEX "port/flat/.*")
    file(GLOB SRC_VR_ALL CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/vr/*.cpp" "${CMAKE_SOURCE_DIR}/port/vr/imgui/*.cpp")
    list(FILTER SRC_VR_ALL EXCLUDE REGEX "port/vr/vr_android_jni\\.cpp$")
    # imgui's SDL2 backend: the PC mirror window's, and there is no window here
    list(FILTER SRC_VR_ALL EXCLUDE REGEX "port/vr/imgui/imgui_impl_sdl2\\.cpp$")
    file(GLOB SRC_VOS_OWN CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/visionos/*.c"
      "${CMAKE_SOURCE_DIR}/port/visionos/*.cpp" "${CMAKE_SOURCE_DIR}/port/visionos/*.m"
      "${CMAKE_SOURCE_DIR}/port/visionos/*.mm")
    list(APPEND SRC_VOS ${SRC_VR_ALL} ${SRC_VOS_OWN} "${CMAKE_SOURCE_DIR}/port/ios/ios_http.mm"
      "${CMAKE_SOURCE_DIR}/port/ios/ios_icloud.mm")
    list(REMOVE_DUPLICATES SRC_VOS)
    add_library(gevr_visionos STATIC ${SRC_VOS})
    add_dependencies(gevr_visionos gevr_buildid)
    target_include_directories(gevr_visionos PRIVATE ${GEVR_INCLUDES} "${ANGLE_DIR}/include")
    target_link_libraries(gevr_visionos PRIVATE ${LIBS} juice-static ${GEVR_WEBRTC_LIB} opus gevr_physics)
    target_compile_options(gevr_visionos PRIVATE
      "SHELL:-include \"${CMAKE_BINARY_DIR}/port/include/versioninfo.h\""
      "SHELL:-include \"${CMAKE_SOURCE_DIR}/port/ios/ios_gl.h\"")
    set(SRC_VOS_OBJC ${SRC_VOS_OWN} "${CMAKE_SOURCE_DIR}/port/ios/ios_http.mm" "${CMAKE_SOURCE_DIR}/port/ios/ios_icloud.mm")
    list(FILTER SRC_VOS_OBJC INCLUDE REGEX "\\.mm?$")
    set_source_files_properties(${SRC_VOS_OBJC} PROPERTIES COMPILE_OPTIONS "-fobjc-arc"
      COMPILE_DEFINITIONS GEVR_IOS_NO_GL_SHIM=1)
    set(GEVR_VOS_DEPS SDL2-static juice-static opus gevr_physics Jolt zlibstatic gevr_lua ${GEVR_WEBRTC_ARCHIVES})
    add_custom_command(TARGET gevr_visionos POST_BUILD
      COMMAND libtool -static -o "${CMAKE_BINARY_DIR}/libgevr_visionos_all.a" "$<TARGET_FILE:gevr_visionos>"
        $<TARGET_FILE:SDL2-static> $<TARGET_FILE:juice-static> $<TARGET_FILE:opus>
        $<TARGET_FILE:gevr_physics> $<TARGET_FILE:Jolt> $<TARGET_FILE:zlibstatic> $<TARGET_FILE:gevr_lua> ${GEVR_WEBRTC_ARCHIVE_FILES}
      COMMENT "libgevr_visionos_all.a: the game and its libraries in one archive")
    add_dependencies(gevr_visionos ${GEVR_VOS_DEPS})
    return()
  endif()
  if(GEVR_IOS)
    # The iOS game: one static library (libgevr_ios.a) with the game, SDL,
    # opus, libjuice and the physics folded in; the Xcode app
    # (port/ios/project.yml) links it with ANGLE's frameworks and Apple's.
    # HTTPS goes through NSURLSession (port/ios/ios_http.mm), not libcurl.
    file(GLOB SRC_IOS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/ios/*.m" "${CMAKE_SOURCE_DIR}/port/ios/*.mm")
    if(GEVR_TVOS)
      # Apple TV: the same library, plus what a TV has instead of iOS's
      # document picker (the local-network upload, port/tvos)
      file(GLOB SRC_TVOS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/tvos/*.m" "${CMAKE_SOURCE_DIR}/port/tvos/*.mm")
      list(APPEND SRC_IOS ${SRC_TVOS})
    endif()
    add_library(gevr_ios STATIC ${SRC} ${SRC_IOS})
    add_dependencies(gevr_ios gevr_buildid)
    target_include_directories(gevr_ios PRIVATE ${GEVR_INCLUDES} "${ANGLE_DIR}/include")
    target_link_libraries(gevr_ios PRIVATE ${LIBS} juice-static ${GEVR_WEBRTC_LIB} opus gevr_physics)
    target_compile_definitions(gevr_ios PRIVATE GEVR_PC_FLAT=1 GEVR_FLAT=1)
    target_compile_options(gevr_ios PRIVATE
      "SHELL:-include \"${CMAKE_BINARY_DIR}/port/include/versioninfo.h\""
      "SHELL:-include \"${CMAKE_SOURCE_DIR}/port/ios/ios_gl.h\"")
    # port/ios's own files make the GL context and call SDL's GL names themselves
    set_source_files_properties(${SRC_IOS} PROPERTIES COMPILE_OPTIONS "-fobjc-arc"
      COMPILE_DEFINITIONS GEVR_IOS_NO_GL_SHIM=1)
    # one archive for Xcode: the dependencies' objects merged in (libtool)
    set(GEVR_IOS_DEPS SDL2-static juice-static opus gevr_physics Jolt zlibstatic gevr_lua ${GEVR_WEBRTC_ARCHIVES})
    add_custom_command(TARGET gevr_ios POST_BUILD
      COMMAND libtool -static -o "${CMAKE_BINARY_DIR}/libgevr_ios_all.a" "$<TARGET_FILE:gevr_ios>"
        $<TARGET_FILE:SDL2-static> $<TARGET_FILE:juice-static> $<TARGET_FILE:opus>
        $<TARGET_FILE:gevr_physics> $<TARGET_FILE:Jolt> $<TARGET_FILE:zlibstatic> $<TARGET_FILE:gevr_lua> ${GEVR_WEBRTC_ARCHIVE_FILES}
      COMMENT "libgevr_ios_all.a: the game and its libraries in one archive")
    add_dependencies(gevr_ios ${GEVR_IOS_DEPS})
    return()
  endif()
  if(NOT WIN32)
    # Linux: libcurl for the services (pc_http.cpp), the desktop's GL
    find_package(CURL REQUIRED)
    find_package(OpenGL REQUIRED)
    find_package(Threads REQUIRED)
  endif()

  function(gevr_pc_target name)
    if(WIN32)
      # the exe's icon (tools/make_icons.py writes port/pc/package/gevr.ico)
      list(APPEND ARGN "${CMAKE_SOURCE_DIR}/port/pc/package/gevr.rc")
    endif()
    add_executable(${name} ${ARGN})
    # the window's icon and the headers' logo, read beside the exe
    foreach(img gevr_icon.rgba gevr_logo.rgba)
      add_custom_command(TARGET ${name} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_SOURCE_DIR}/port/pc/package/${img}" "$<TARGET_FILE_DIR:${name}>")
    endforeach()
    add_dependencies(${name} gevr_buildid)
    target_include_directories(${name} PRIVATE ${GEVR_INCLUDES})
    if(WIN32)
      # SHELL: keeps each -include with its file (CMake drops a repeated option)
      target_compile_options(${name} PRIVATE "SHELL:-include \"${CMAKE_BINARY_DIR}/port/include/versioninfo.h\""
        "SHELL:-include \"${CMAKE_SOURCE_DIR}/port/pc/pc_compat.h\"")
      target_link_libraries(${name} ${LIBS} juice-static ${GEVR_WEBRTC_LIB} opus gevr_physics
        opengl32 ws2_32 iphlpapi winmm bcrypt imm32 version setupapi psapi winhttp comdlg32 dbghelp)
      # -mwindows: a Windows program, no console window to close the game with
      # (port/pc/pc_console.c; the log is gevr.log)
      target_link_options(${name} PRIVATE -static -mwindows -Wl,--error-limit=0)
    else()
      target_compile_options(${name} PRIVATE "SHELL:-include \"${CMAKE_BINARY_DIR}/port/include/versioninfo.h\"")
      target_link_libraries(${name} ${LIBS} juice-static ${GEVR_WEBRTC_LIB} opus gevr_physics
        CURL::libcurl OpenGL::GL Threads::Threads ${CMAKE_DL_LIBS} m)
      # libphonon.so and the rest found beside the binary, as on Windows
      set_target_properties(${name} PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
      if(GEVR_STEAMAUDIO_LINUX AND EXISTS "${GEVR_STEAMAUDIO_LINUX}/libphonon.so")
        target_include_directories(${name} PRIVATE "${CMAKE_SOURCE_DIR}/port/external/steamaudio/include")
        target_compile_definitions(${name} PRIVATE GEVR_STEAMAUDIO=1)
        target_link_libraries(${name} "${GEVR_STEAMAUDIO_LINUX}/libphonon.so")
        add_custom_command(TARGET ${name} POST_BUILD
          COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${GEVR_STEAMAUDIO_LINUX}/libphonon.so" "$<TARGET_FILE_DIR:${name}>")
      endif()
    endif()
    # Steam Audio for voice chat (net_spatial.c), the Quest's 4.8.1
    if(WIN32 AND GEVR_STEAMAUDIO_WIN AND EXISTS "${GEVR_STEAMAUDIO_WIN}/phonon.lib")
      target_include_directories(${name} PRIVATE "${CMAKE_SOURCE_DIR}/port/external/steamaudio/include")
      target_compile_definitions(${name} PRIVATE GEVR_STEAMAUDIO=1)
      target_link_libraries(${name} "${GEVR_STEAMAUDIO_WIN}/phonon.lib")
      add_custom_command(TARGET ${name} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${GEVR_STEAMAUDIO_WIN}/phonon.dll" "$<TARGET_FILE_DIR:${name}>")
    endif()
  endfunction()

  # the flat game: SRC as assembled above
  gevr_pc_target(GoldenEyeVR ${SRC})
  target_compile_definitions(GoldenEyeVR PRIVATE GEVR_PC_FLAT=1 GEVR_FLAT=1)

  # PC VR: the flat stand-ins out, the Quest's VR layer and window in.
  # Windows: Khronos's loader (GEVR_OPENXR_WIN); Linux: the distro's
  # (libopenxr-dev, pkg-config "openxr") over GLX.
  set(GEVR_PCVR_BUILD OFF)
  if(WIN32 AND GEVR_OPENXR_WIN AND EXISTS "${GEVR_OPENXR_WIN}/openxr_loader.lib")
    set(GEVR_PCVR_BUILD ON)
  elseif(NOT WIN32)
    set(GEVR_OPENXR_LINUX "" CACHE PATH "Prefix of the OpenXR loader's headers and library (default: the system's)")
    find_path(OPENXR_INCLUDE_DIR openxr/openxr.h HINTS "${GEVR_OPENXR_LINUX}/include")
    find_library(OPENXR_LIBRARY NAMES openxr_loader HINTS "${GEVR_OPENXR_LINUX}/lib/x86_64-linux-gnu" "${GEVR_OPENXR_LINUX}/lib")
    find_package(X11 QUIET)
    if(OPENXR_INCLUDE_DIR AND OPENXR_LIBRARY AND X11_FOUND)
      set(GEVR_PCVR_BUILD ON)
    endif()
  endif()
  if(GEVR_PCVR_BUILD)
    set(SRC_PCVR ${SRC})
    list(FILTER SRC_PCVR EXCLUDE REGEX "port/flat/.*")   # with port/flat/window
    file(GLOB SRC_VR_ALL CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/port/vr/*.cpp" "${CMAKE_SOURCE_DIR}/port/vr/imgui/*.cpp")
    list(FILTER SRC_VR_ALL EXCLUDE REGEX "port/vr/vr_android_jni\\.cpp$")
    list(APPEND SRC_PCVR ${SRC_VR_ALL} "${CMAKE_SOURCE_DIR}/port/fast3d/gfx_sdl2.cpp")
    list(REMOVE_DUPLICATES SRC_PCVR)
    gevr_pc_target(GoldenEyeVR-VR ${SRC_PCVR})
    if(WIN32)
      target_compile_definitions(GoldenEyeVR-VR PRIVATE GEVR_PCVR=1
        XR_USE_PLATFORM_WIN32=1 XR_USE_GRAPHICS_API_OPENGL=1)
      target_link_libraries(GoldenEyeVR-VR "${GEVR_OPENXR_WIN}/openxr_loader.lib")
      add_custom_command(TARGET GoldenEyeVR-VR POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${GEVR_OPENXR_WIN}/openxr_loader.dll" "$<TARGET_FILE_DIR:GoldenEyeVR-VR>")
      message(STATUS "PC VR: GoldenEyeVR-VR (OpenXR loader in ${GEVR_OPENXR_WIN})")
    else()
      target_compile_definitions(GoldenEyeVR-VR PRIVATE GEVR_PCVR=1
        XR_USE_PLATFORM_XLIB=1 XR_USE_GRAPHICS_API_OPENGL=1)
      target_include_directories(GoldenEyeVR-VR PRIVATE "${OPENXR_INCLUDE_DIR}" ${X11_INCLUDE_DIR})
      target_link_libraries(GoldenEyeVR-VR "${OPENXR_LIBRARY}" ${X11_LIBRARIES})
      message(STATUS "PC VR: GoldenEyeVR-VR (the system's OpenXR loader, GLX)")
    endif()
  else()
    message(STATUS "PC VR: no OpenXR loader (GEVR_OPENXR_WIN, or Linux's libopenxr-dev + X11), the flat game only")
  endif()
  return()
endif()

# Output target
add_library(gevr SHARED ${SRC})
add_dependencies(gevr gevr_buildid)
target_include_directories(gevr PRIVATE ${GEVR_INCLUDES})
target_compile_options(gevr PRIVATE -include "${CMAKE_BINARY_DIR}/port/include/versioninfo.h")
add_library(steamaudio SHARED IMPORTED)
set_target_properties(steamaudio PROPERTIES IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/port/external/steamaudio/lib/android-armv8/libphonon.so")
target_include_directories(gevr PRIVATE "${CMAKE_SOURCE_DIR}/port/external/steamaudio/include")
target_compile_definitions(gevr PRIVATE GEVR_STEAMAUDIO=1)
if(GEVR_MOBILE)
  target_link_libraries(gevr ${LIBS} juice-static ${GEVR_WEBRTC_LIB} opus steamaudio gevr_physics)
  # Play's 16 KB pages (Android 15+); harmless when sideloaded
  target_link_options(gevr PRIVATE -Wl,-z,max-page-size=16384)
else()
  target_link_libraries(gevr ${LIBS} openxr_loader juice-static ${GEVR_WEBRTC_LIB} opus steamaudio gevr_physics)
endif()

# Vision Pro (docs/mobile-platforms.md): Klepton runs this APK without
# MainActivity, so port/pc's ports of the Java services (friends, the internet
# lobby, mods, reports, the update check) answer what Java answers on the
# Quest; gevrAndroidJava picks at run time and the Quest keeps its Java.
# HTTPS is libcurl over mbedTLS with curl's Mozilla CA bundle built in: no
# Android trust store answers there.
if(NOT GEVR_MOBILE)
  file(STRINGS "${CMAKE_SOURCE_DIR}/android/app/build.gradle" GEVR_VERSION_LINE REGEX "versionName \"[^\"]+\"")
  string(REGEX REPLACE ".*versionName \"([^\"]+)\".*" "\\1" GEVR_APP_VERSION "${GEVR_VERSION_LINE}")
  target_sources(gevr PRIVATE
    "${CMAKE_SOURCE_DIR}/port/pc/pc_http.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/pc_files.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/pc_services.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/pc_friends.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/pc_lobby.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/pc_mods.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/pc_reports.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/pc_updater.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/gevr_sync.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/gevr_sync_core.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/gevr_sync_drive.cpp"
    "${CMAKE_SOURCE_DIR}/port/pc/gevr_sync_files.cpp")
  target_compile_definitions(gevr PRIVATE GEVR_NATIVE_SERVICES=1 "GEVR_APP_VERSION=\"${GEVR_APP_VERSION}\"")

  include(FetchContent)
  set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
  set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(GEN_FILES OFF CACHE BOOL "" FORCE)
  set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
  set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
  set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
  # mbedTLS and curl static, inside libgevr.so (the APK's other libraries are shared)
  set(GEVR_SHARED_BEFORE_TLS ${BUILD_SHARED_LIBS})
  set(BUILD_SHARED_LIBS OFF)
  FetchContent_Declare(mbedtls
    URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.7/mbedtls-3.6.7.tar.bz2
    URL_HASH SHA256=a7e8bcbec0e6f761b4af24f25677626b35f762f68eef79c08677a363212d11f6)
  FetchContent_MakeAvailable(mbedtls)

  # curl finds mbedTLS by these (its CMake/FindMbedTLS.cmake): the targets above
  set(MBEDTLS_INCLUDE_DIR "${mbedtls_SOURCE_DIR}/include" CACHE PATH "" FORCE)
  set(MBEDTLS_LIBRARY mbedtls CACHE STRING "" FORCE)
  set(MBEDX509_LIBRARY mbedx509 CACHE STRING "" FORCE)
  set(MBEDCRYPTO_LIBRARY mbedcrypto CACHE STRING "" FORCE)
  set(HAVE_MBEDTLS_DES_CRYPT_ECB 0 CACHE INTERNAL "")   # a link test against targets not built yet
  foreach(opt CURL_USE_MBEDTLS HTTP_ONLY CURL_DISABLE_INSTALL BUILD_STATIC_LIBS)
    set(${opt} ON CACHE BOOL "" FORCE)
  endforeach()
  foreach(opt CURL_USE_OPENSSL CURL_USE_PKGCONFIG BUILD_CURL_EXE BUILD_LIBCURL_DOCS BUILD_MISC_DOCS
              ENABLE_CURL_MANUAL BUILD_EXAMPLES CURL_USE_LIBPSL CURL_USE_LIBSSH2 CURL_USE_LIBSSH
              USE_NGHTTP2 USE_LIBIDN2 CURL_BROTLI CURL_ZSTD CURL_ZLIB ENABLE_UNIX_SOCKETS CURL_CA_FALLBACK)
    set(${opt} OFF CACHE BOOL "" FORCE)
  endforeach()
  set(CURL_CA_BUNDLE "none" CACHE STRING "" FORCE)
  set(CURL_CA_PATH "none" CACHE STRING "" FORCE)
  FetchContent_Declare(curl
    URL https://curl.se/download/curl-8.23.0.tar.xz
    URL_HASH SHA256=8dadd7d2536a314f982ad05a651b713f426bf7d02cc2c76cffb9796f2218e6c5)
  FetchContent_MakeAvailable(curl)
  set(BUILD_SHARED_LIBS ${GEVR_SHARED_BEFORE_TLS})

  # curl's extract of Mozilla's roots, as a C array (pc_http.cpp's CURLOPT_CAINFO_BLOB)
  set(GEVR_CACERT "${CMAKE_BINARY_DIR}/cacert-2026-11-05.pem")
  if(NOT EXISTS "${GEVR_CACERT}")
    file(DOWNLOAD https://curl.se/ca/cacert-2026-11-05.pem "${GEVR_CACERT}" TLS_VERIFY ON
      EXPECTED_HASH SHA256=427c064216761a1e72a8b30f0d954d08cb6e4435a82091fb865afd20c8497285)
  endif()
  if(NOT EXISTS "${CMAKE_BINARY_DIR}/gevr_cacert.c")
    file(READ "${GEVR_CACERT}" GEVR_CACERT_HEX HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," GEVR_CACERT_BYTES "${GEVR_CACERT_HEX}")
    file(WRITE "${CMAKE_BINARY_DIR}/gevr_cacert.c"
      "#include <stddef.h>\nconst unsigned char gevr_cacert_pem[] = {${GEVR_CACERT_BYTES}0x00};\n"
      "const size_t gevr_cacert_pem_size = sizeof(gevr_cacert_pem) - 1;\n")
  endif()
  target_sources(gevr PRIVATE "${CMAKE_BINARY_DIR}/gevr_cacert.c")
  target_link_libraries(gevr CURL::libcurl)
endif()
# Discord's Social SDK (port/vr/vr_discord.cpp), when android/app/build.gradle found it.
option(GEVR_DISCORD "Link Discord's Social SDK (its prefab package)" OFF)
if(GEVR_DISCORD)
  find_package(discord_partner_sdk REQUIRED CONFIG)
  target_link_libraries(gevr discord_partner_sdk::discord_partner_sdk)
  target_compile_definitions(gevr PRIVATE GEVR_DISCORD=1)
endif()
target_link_options(gevr PRIVATE -Wl,--error-limit=0)

# Alias for legacy Android loader references.
add_library(pd ALIAS gevr)
