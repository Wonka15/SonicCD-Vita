# 🟢 HOW IT WORKS: builds SonicCD.vpk for the PS Vita. This version does not use OpenGL (or vitaGL): the CPU draws the
# picture and SDL2 shows it through GXM, the Vita's own graphics system. See RSDKv3/FastScreen.cpp.
# 🔴 DEBUG: the game files are NOT in the VPK, and must never be added. Players bring their own Data.rsdk.
#
#   cd RSDKv3.vita && cmake -B build && cmake --build build
cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(SonicCD C CXX)
include("${VITASDK}/share/vita.cmake" REQUIRED)

# 🟣 BEGINNER TIP: raise the version for every new VPK, so the Vita offers it as an update. Always 00.00 style.
set(VITA_APP_NAME "Sonic CD")
set(VITA_TITLEID  "WNKS00001")
set(VITA_VERSION  "01.00")
# ATTRIBUTE2=12 lets the game use more memory.
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d PARENTAL_LEVEL=1 -d ATTRIBUTE2=12")

# The engine's license says ready-made builds must have the Sonic Origins Plus content switched off.
option(RETRO_DISABLE_PLUS "Disable Plus. Must stay ON for any build you share." ON)
option(RETRO_MOD_LOADER "Load mods from ux0:data/SonicCD/mods" ON)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
file(STRINGS ${ROOT}/CMakeLists.txt DECOMP_VERSION_LINE REGEX "set\\(DECOMP_VERSION")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" DECOMP_VERSION "${DECOMP_VERSION_LINE}")

file(GLOB ENGINE_SOURCES ${ROOT}/RSDKv3/*.cpp ${ROOT}/dependencies/all/tinyxml2/tinyxml2.cpp)
add_executable(${PROJECT_NAME} ${ENGINE_SOURCES} ${ROOT}/dependencies/all/theoraplay/theoraplay.c)

target_include_directories(${PROJECT_NAME} PRIVATE ${ROOT}/RSDKv3 ${ROOT}/dependencies/all/theoraplay ${ROOT}/dependencies/all/tinyxml2)
target_compile_definitions(${PROJECT_NAME} PRIVATE
  RETRO_USE_SDL2=1
  RETRO_USING_OPENGL=0
  RETRO_USE_MOD_LOADER=$<BOOL:${RETRO_MOD_LOADER}>
  RETRO_DISABLE_PLUS=$<BOOL:${RETRO_DISABLE_PLUS}>
  RSDK_AUTOBUILD=$<BOOL:${RETRO_DISABLE_PLUS}>
  DECOMP_VERSION="${DECOMP_VERSION}"
)
target_compile_options(${PROJECT_NAME} PRIVATE
  -O3 -fsigned-char -fno-strict-aliasing -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -w
  $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17 -fpermissive>)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
target_link_directories(${PROJECT_NAME} PRIVATE ${SDL2_STATIC_LIBRARY_DIRS})
target_link_libraries(${PROJECT_NAME}
  ${SDL2_STATIC_LIBRARIES}
  theoradec vorbisfile vorbis ogg
  SceGxm_stub SceDisplay_stub SceCtrl_stub SceAppMgr_stub SceAppUtil_stub SceAudio_stub SceAudioIn_stub
  SceSysmodule_stub SceIofilemgr_stub SceCommonDialog_stub SceTouch_stub SceHid_stub SceMotion_stub
  ScePower_stub SceProcessmgr_stub pthread m
)

vita_create_self(${PROJECT_NAME}.self ${PROJECT_NAME} UNSAFE)
vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} ${PROJECT_NAME}.self
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys sce_sys
  FILE ${ROOT}/LICENSE.md LICENSE.md
)
